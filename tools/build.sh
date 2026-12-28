#!/bin/sh
# build.sh — build the loader and the kernels into out/.
set -eu
cd "$(dirname "$0")/.."
rm -rf out/obj
mkdir -p out/obj out/card/EFI/BOOT out/symbols

# Whoever has this key may ask the monitor everything (monitor/net/http.h).
[ -s out/key ] ||
    (umask 077; od -An -tx1 -N16 /dev/urandom | tr -d ' \n' >out/key)

warnings="-Wall -Wextra -Werror -Wno-unused-parameter"
common="-std=c11 -O2 -g -ffreestanding -fno-stack-protector -mno-red-zone
    -fshort-wchar $warnings"
# the loader is a Windows program, as the firmware wants it
loader="--target=x86_64-pc-windows-msvc -mno-stack-arg-probe $common"
# No SSE: a kernel that never touches those registers need not save them. The
# two flags after it keep every caller visible in the report of a fault.
kernel="--target=x86_64-unknown-elf -mcmodel=kernel -fno-pic -mno-sse -mno-mmx
    -fno-omit-frame-pointer -fno-optimize-sibling-calls -fno-builtin $common"

# compile KIND SOURCE...: prints the names of the object files
compile() {
    kind=$1
    shift
    eval "flags=\$$kind"
    for source; do
        object=out/obj/$kind-$(echo "$source" | tr / -).o
        clang $flags -MJ "$object.json" -c "$source" -o "$object"
        echo "$object"
    done
}

# in lines of their own, so that an error ends this script
loader_objects=$(compile loader boot/uefi/main.c boot/acpi.c boot/image.c \
    boot/crash.c lib/base/base.c)
shared_objects=$(compile kernel arch/x86_64/*.S arch/x86_64/*.c boot/crash.c \
    lib/base/base.c lib/kernel/*.c)
nucleus_objects=$(compile kernel nucleus/*.c nucleus/memory/*.c)
monitor_objects=$(compile kernel monitor/*.c monitor/*/*.c monitor/page/page.S \
    boot/image.c boot/symbols.c)

lld-link /nologo /subsystem:efi_application /entry:efi_main /nodefaultlib \
    /machine:x64 /Brepro /out:out/card/EFI/BOOT/BOOTX64.EFI $loader_objects
link="ld.lld -static -T arch/x86_64/kernel.ld --build-id=sha1
    -z max-page-size=4096"
$link -o out/nucleus.elf $shared_objects $nucleus_objects
$link -o out/monitor.elf $shared_objects $monitor_objects
# how each file was compiled, for editors and for reader/
{ echo "["; cat out/obj/*.json | sed '$ s/,$//'; echo "]"; } \
    >out/compile_commands.json
# The card gets the kernels with the names of their functions, but without the
# numbers of source lines, which are ten times as large. Those stay here under
# the build's number, so that tools/where can explain an older build, too.
for kernel in nucleus monitor; do
    llvm-objcopy --strip-debug out/$kernel.elf out/card/$kernel.elf
    id=$(llvm-readelf -n out/$kernel.elf |
        awk '/Build ID/ { print substr($3, 1, 16) }')
    cp out/$kernel.elf "out/symbols/$id.elf"
done
ls -l out/card/EFI/BOOT/BOOTX64.EFI out/card/*.elf |
    awk '{ print "build.sh: " $NF ", " $5 " bytes" }'
