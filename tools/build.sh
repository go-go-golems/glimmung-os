#!/bin/sh
# build.sh — build the loader and the kernels into out/.
set -eu
cd "$(dirname "$0")/.."
rm -rf out/obj
mkdir -p out/obj out/card/EFI/BOOT out/symbols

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
loader_objects=$(compile loader boot/uefi/main.c boot/image.c boot/crash.c \
    lib/base/base.c)
nucleus_objects=$(compile kernel arch/x86_64/*.S arch/x86_64/*.c \
    boot/crash.c lib/base/base.c nucleus/*.c nucleus/memory/*.c)

lld-link /nologo /subsystem:efi_application /entry:efi_main /nodefaultlib \
    /machine:x64 /Brepro /out:out/card/EFI/BOOT/BOOTX64.EFI $loader_objects
ld.lld -static -T arch/x86_64/kernel.ld --build-id=sha1 -z max-page-size=4096 \
    -o out/nucleus.elf $nucleus_objects
# how each file was compiled, for editors and for reader/
{ echo "["; cat out/obj/*.json | sed '$ s/,$//'; echo "]"; } \
    >out/compile_commands.json
# The card gets the kernel without its symbols. They stay here under the build's
# number, so that tools/where can explain the crash of an older build, too.
llvm-objcopy --strip-all out/nucleus.elf out/card/nucleus.elf
id=$(llvm-readelf -n out/nucleus.elf | awk '/Build ID/ { print substr($3, 1, 16) }')
cp out/nucleus.elf "out/symbols/$id.elf"
ls -l out/card/EFI/BOOT/BOOTX64.EFI out/card/nucleus.elf |
    awk '{ print "build.sh: " $NF ", " $5 " bytes" }'
