#!/bin/sh
# build.sh — build the loader and the kernels into out/.
set -eu
cd "$(dirname "$0")/.."
mkdir -p out/obj out/card/EFI/BOOT

warnings="-Wall -Wextra -Werror -Wno-unused-parameter"
common="-std=c11 -O2 -g -ffreestanding -fno-stack-protector -mno-red-zone
    -fshort-wchar $warnings"
# the loader is a Windows program, as the firmware wants it
loader="--target=x86_64-pc-windows-msvc -mno-stack-arg-probe $common"
# no SSE: a kernel that never touches those registers need not save them
kernel="--target=x86_64-unknown-elf -mcmodel=kernel -fno-pic -mno-sse -mno-mmx
    -fno-omit-frame-pointer -fno-builtin $common"

# compile KIND SOURCE...: prints the names of the object files
compile() {
    kind=$1
    shift
    eval "flags=\$$kind"
    for source; do
        object=out/obj/$kind-$(echo "${source%.*}" | tr / -).o
        clang $flags -MJ "$object.json" -c "$source" -o "$object"
        echo "$object"
    done
}

lld-link /nologo /subsystem:efi_application /entry:efi_main /nodefaultlib \
    /machine:x64 /Brepro /out:out/card/EFI/BOOT/BOOTX64.EFI \
    $(compile loader boot/uefi/main.c boot/image.c lib/base/base.c)

ld.lld -static -T arch/x86_64/kernel.ld --build-id=sha1 -z max-page-size=4096 \
    -o out/nucleus.elf $(compile kernel arch/x86_64/entry.S \
    arch/x86_64/processor.c arch/x86_64/serial.c lib/base/base.c nucleus/*.c \
    nucleus/memory/*.c)
# how each file was compiled, for editors and for reader/
{ echo "["; cat out/obj/*.json | sed '$ s/,$//'; echo "]"; } \
    >out/compile_commands.json
# the card gets it without the symbols, which stay here
llvm-objcopy --strip-all out/nucleus.elf out/card/nucleus.elf
ls -l out/card/EFI/BOOT/BOOTX64.EFI out/card/nucleus.elf |
    awk '{ print "build.sh: " $NF ", " $5 " bytes" }'
