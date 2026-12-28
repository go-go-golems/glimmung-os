#!/bin/sh
# run.sh — all tests, a few at a time. Each one is a function below that ends
# with 0 if the machine did what it should. Start it with
#
#   SHORT=1 tools/careful.sh tests/run.sh [NAME ...]
set -u
cd "$(dirname "$0")/.."
out=out/tests
mkdir -p "$out"
# The firmware lets processors spin that have nothing to do, and careful.sh
# allows us two and a half. So one, unless a test needs more.
export PROCESSORS=1

# boots TEXT [key=value ...]: TEXT has to appear in the log of a run
boots() {
    text=$1
    shift
    RUN=test-$name tools/qemu.sh "$@" &&
        grep -qF "$text" "out/run/test-$name/serial.txt"
}

# with_nucleus FILE TEXT: the same with another nucleus.elf on the card
with_nucleus() {
    rm -rf "$out/$name-card"
    cp -r out/card "$out/$name-card"
    if [ "$1" = none ]; then
        rm "$out/$name-card/nucleus.elf"
    else
        cp "$1" "$out/$name-card/nucleus.elf"
    fi
    CARD=$out/$name-card boots "$2"
}

# the number that the linker wrote is the number that the nucleus prints
test_start() {
    id=$(llvm-readelf -n out/nucleus.elf | awk '/Build ID/ { print $3 }')
    boots "nucleus: build $(echo "$id" | cut -c1-16)"
}
test_half() {
    head -c 6000 out/card/nucleus.elf >"$out/half.elf"
    with_nucleus "$out/half.elf" "the end of the file is missing"
}
test_text() { with_nucleus /etc/hostname "this is not an ELF file"; }
test_none() { with_nucleus none "there is no nucleus.elf"; }

# the memory code, compiled for the workstation
test_memory() {
    clang -std=gnu11 -g -Wall -Wextra -Werror -Wno-unused-parameter \
        -fsanitize=address,undefined -o "$out/memory" tests/memory.c \
        boot/image.c nucleus/memory/frames.c lib/base/base.c &&
        "$out/memory"
}
# every frame that the nucleus calls free can be written
test_frames() {
    boots "are free again" trial=memory
    awk '/^trial memory/ { ok = $3 == $5 && $3 == $11 } END { exit !ok }' \
        "out/run/test-$name/serial.txt"
}

# fails TRIAL TEXT: the report says TEXT, and tools/where finds the line of
# nucleus/trials.c with the comment "planted: TRIAL"
fails() {
    boots "$2" "trial=$1" || return 1
    line=$(grep -n "planted: $1 " nucleus/trials.c | cut -d: -f1)
    tools/where "out/run/test-$name/serial.txt" | tee "$out/$name.where" |
        grep "nucleus/trials.c:$line\$"
}
test_null() { fails null "writing to 10, where nothing is mapped"; }
test_constant() { fails constant "which this page does not allow"; }
test_data() { fails data "running ffffffff8"; }
test_divide() { fails divide "division error"; }
test_address() { fails address "general protection fault"; }
test_stack() { fails stack "double fault"; }
# this trap is not a mistake: the program goes on
test_breakpoint() { boots "and on it goes" trial=breakpoint; }

# this script calls itself for each of them
if [ "${1:-}" = --one ]; then
    name=$2
    if "test_$name" >"$out/$name.txt" 2>&1; then
        echo "ok      $name"
    else
        echo "FAILED  $name: $out/$name.txt"
        exit 1
    fi
    exit
fi
[ $# -gt 0 ] || set -- $(sed -n 's/^test_\([a-z_]*\)().*/\1/p' "$0")
printf '%s\n' "$@" | xargs -P "${AT_ONCE:-3}" -n 1 "tests/run.sh" --one
