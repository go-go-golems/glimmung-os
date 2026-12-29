#!/bin/sh
# build.sh — build the loader, the kernels and the programs into out/.
set -eu
cd "$(dirname "$0")/.."
rm -rf out/obj
mkdir -p out/obj out/card/EFI/BOOT out/symbols

# Whoever has this key may ask the monitor everything (lib/net/http.h).
# The other one is for the services of the nucleus's programs.
for key in key web-key; do
    [ -s out/$key ] ||
        (umask 077; od -An -tx1 -N16 /dev/urandom | tr -d ' \n' >out/$key)
done

warnings="-Wall -Wextra -Werror -Wno-unused-parameter"
# The path of this folder must not be in the result: the same source gives the
# same file everywhere, with the same build number.
common="-std=c11 -O2 -g -ffreestanding -fno-stack-protector -mno-red-zone
    -fshort-wchar -ffile-prefix-map=$PWD=. -gno-record-command-line $warnings"
# the loader is a Windows program, as the firmware wants it
loader="--target=x86_64-pc-windows-msvc -mno-stack-arg-probe $common"
# No SSE: a kernel that never touches those registers need not save them. The
# two flags after it keep every caller visible in the report of a fault.
kernel="--target=x86_64-unknown-elf -mcmodel=kernel -fno-pic -mno-sse -mno-mmx
    -fno-omit-frame-pointer -fno-optimize-sibling-calls -fno-builtin $common"

# The headers whose structures the monitor reads in the nucleus's memory, as one
# number. The preprocessor takes the comments out (lib/kernel/layout.c).
layout=$(clang $kernel -DLAYOUT=0 -E -P lib/kernel/layout.c | sha1sum |
    cut -c 1-16)
kernel="$kernel -DLAYOUT=0x${layout}ull"

# SQLite, for the monitor and for the program store. It is compiled when something in
# vendor/sqlite has changed, because that takes 13 seconds. It needs fractions,
# so this part may use SSE.
sql=out/sqlite
if ! cat vendor/sqlite/*.txt vendor/sqlite/include/* vendor/sqlite/SHA256SUMS |
    sha1sum | cmp -s - $sql/made-from; then
    echo "build.sh: compiling SQLite"
    mkdir -p $sql
    (cd vendor/sqlite && sha256sum --quiet -c SHA256SUMS)
    unzip -q -j -o vendor/sqlite/sqlite-amalgamation-*.zip '*/sqlite3.[ch]' \
        -d $sql
    clang --target=x86_64-unknown-elf -mcmodel=kernel -fno-pic -mno-red-zone \
        -fno-omit-frame-pointer -fno-stack-protector -std=c11 -Os -g1 -w \
        -nostdlibinc -isystem vendor/sqlite/include \
        @vendor/sqlite/options.txt -c $sql/sqlite3.c -o $sql/sqlite3.o
    cat vendor/sqlite/*.txt vendor/sqlite/include/* vendor/sqlite/SHA256SUMS |
        sha1sum >$sql/made-from
fi

# Programs run at another level and at low addresses.
program="--target=x86_64-unknown-elf -fno-pic
    -fno-omit-frame-pointer -fno-optimize-sibling-calls -fno-builtin $common"

# QuickJS and its mathematics, for the program js. It is compiled when one of
# its files or an option has changed, because that takes 40 seconds. What the
# program does not use, the linker leaves out: it needs sections for that.
runtime="$program -nostdlibinc -isystem runtimes/quickjs/include
    -ffunction-sections -fdata-sections"
engine="$runtime -std=gnu11 -fno-math-errno -g1 -w
    -DCONFIG_VERSION=\"$(cat vendor/quickjs/VERSION)\""
js=out/quickjs
engine_is() {
    # wherever this folder is, it is the same engine
    { echo "$engine" | sed "s|$PWD||"; clang --version
      cat vendor/quickjs/*.[ch] vendor/musl/*.[ch] \
          runtimes/quickjs/include/*.h runtimes/quickjs/include/*/*.h; } |
        sha1sum
}
if ! engine_is | cmp -s - $js/made-from; then
    echo "build.sh: compiling QuickJS"
    rm -rf $js
    mkdir -p $js
    for folder in vendor/quickjs vendor/musl; do
        (cd $folder && sha256sum --quiet -c SHA256SUMS)
    done
    for source in vendor/quickjs/*.c vendor/musl/*.c; do
        clang $engine -c "$source" -o "$js/$(basename "$source" .c).o"
    done
    engine_is >$js/made-from
fi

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
loader_objects=$(compile loader boot/uefi/main.c boot/uefi/x86_64.c boot/acpi.c boot/image.c \
    boot/crash.c arch/x86_64/traps_text.c lib/base/base.c)
shared_objects=$(compile kernel arch/x86_64/*.S arch/x86_64/*.c boot/crash.c \
    lib/base/base.c lib/kernel/*.c)
# everything of the nucleus but what is only for another processor
nucleus_objects=$(compile kernel \
    $(ls nucleus/*.c nucleus/*/*.c | grep -v ^nucleus/aarch64/) lib/program/*.c)
program_objects=$(compile program programs/lib/*.c lib/program/*.c lib/base/base.c)
runtime_objects=$(compile runtime runtimes/quickjs/*.c)
monitor_objects="$(compile kernel monitor/*.c monitor/history/*.c monitor/x86_64/*.[cS] monitor/page/*.S \
    lib/net/*.c lib/usb/*.c lib/store/*.c \
    boot/image.c boot/symbols.c) $sql/sqlite3.o"

lld-link /nologo /subsystem:efi_application /entry:efi_main /nodefaultlib \
    /machine:x64 /Brepro /out:out/card/EFI/BOOT/BOOTX64.EFI $loader_objects
link="ld.lld -static -T arch/kernel.ld --build-id=sha1
    -z max-page-size=4096"
$link -o out/nucleus.elf $shared_objects $nucleus_objects
$link -o out/monitor.elf $shared_objects $monitor_objects
# init is the first one in the bundle, and the nucleus starts only that one
mkdir -p out/programs
bundled=
link_program() {
    name=$1
    shift
    ld.lld -static -T programs/program.ld -z max-page-size=4096 \
        -o "out/programs/$name.elf" "$@" $program_objects
    llvm-objcopy --strip-all "out/programs/$name.elf" "out/obj/$name.elf"
    bundled="$bundled out/obj/$name.elf"
}
for source in programs/init.c $(ls programs/*.c | grep -v '/init.c$'); do
    name=$(basename "$source" .c)
    more=
    [ ! -d "programs/$name" ] || more=programs/$name/*.c
    objects=$(compile program "$source" $more)
    link_program "$name" $objects
done
objects=$(compile program services/http/*.c lib/net/*.c)
link_program http $objects
objects=$(compile program services/usb/*.c lib/usb/*.c boot/image.c)
link_program usb $objects
objects=$(compile program services/store/*.c lib/store/*.c)
link_program store $objects $sql/sqlite3.o
ld.lld -static --gc-sections -T programs/program.ld -z max-page-size=4096 \
    -o out/programs/js.elf $runtime_objects $js/*.o $program_objects
llvm-objcopy --strip-all out/programs/js.elf out/obj/js.elf
python3 tools/bundle.py out/card/programs.bin $bundled out/obj/js.elf js/*.js \
    services/*/service.js
# how each file was compiled, for editors and for Marginalia
{ echo "["; cat out/obj/*.json | sed '$ s/,$//'; echo "]"; } \
    >out/compile_commands.json
# The card gets the kernels with the names of their functions, but without the
# numbers of source lines, which are twice as large. Those stay here under
# the build's number, so that tools/where can explain an older build, too.
for kernel in nucleus monitor; do
    llvm-objcopy --strip-debug out/$kernel.elf out/card/$kernel.elf
    id=$(llvm-readelf -n out/$kernel.elf |
        awk '/Build ID/ { print substr($3, 1, 16) }')
    cp out/$kernel.elf "out/symbols/$id.elf"
done
ls -l out/card/EFI/BOOT/BOOTX64.EFI out/card/*.elf |
    awk '{ print "build.sh: " $NF ", " $5 " bytes" }'
