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

# boots TEXT [key=value ...]: TEXT has to appear in the log of a run. The
# firmware's variables are new, or a crash record from an earlier run would
# change this one. boots_again keeps them.
boots() {
    rm -f "out/run/test-$name/variables.fd"
    boots_again "$@"
}
boots_again() {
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
test_none() { with_nucleus none "nucleus.elf is missing"; }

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

# planted TRIAL TEXT FILE: a report in FILE says TEXT, and tools/where finds the
# line of nucleus/trials.c with "planted: TRIAL"
planted() {
    grep -F "$2" "$3" || return 1
    line=$(grep -n "planted: $1 " nucleus/trials.c | cut -d: -f1)
    tools/where "$3" | tee "out/run/test-$name/where.txt" |
        grep "nucleus/trials.c:$line\$"
}
# fails TRIAL TEXT: the nucleus reports it, just before the restart
fails() {
    UNTIL="the machine restarts" boots "the record is stored" "trial=$1" &&
        planted "$1" "$2" "out/run/test-$name/serial.txt"
}
# survives TRIAL TEXT: and the next start reports it, in a file on the card
survives() {
    boots "the run before this one crashed" "trial=$1" &&
        planted "$1" "$2" "out/run/test-$name/crashes.txt"
}
test_null() { survives null "writing to 10, where nothing is mapped"; }
test_constant() { fails constant "which this page does not allow"; }
test_data() { fails data "running ffffffff8"; }
test_divide() { fails divide "division error"; }
test_address() { fails address "general protection fault"; }
test_stack() { survives stack "the stack is full"; }
# a kernel that crashes at every start: the loader stops, and tries again later
test_repeat() {
    boots "it crashed too often in a row" trial=null repeat=yes &&
        [ "$(grep -c "crash [123] in a row" \
            "out/run/test-$name/crashes.txt")" = 3 ] &&
        boots_again "nucleus: end of run"
}
test_record() {
    clang -std=gnu11 -g -Wall -Wextra -Werror \
        -fsanitize=address,undefined -o "$out/record" tests/crash.c \
        boot/crash.c lib/base/base.c && "$out/record"
}
# this trap is not a mistake: the program goes on
test_breakpoint() { boots "and on it goes" trial=breakpoint; }

# a whole card in a USB reader: start, crash, restart and report
test_card() {
    # it replaces the image of the last test, because that is one of ours
    tools/make-card "$out/card.img" || return 1
    DISK=$out/card.img survives null "writing to 10, where nothing is mapped"
}
# What must not be written is refused: this computer's own disks and their
# parts, files of others, devices that are no disks. --check never writes.
test_refuse() {
    cp AGENTS.md "$out/not-a-card"
    bad=0
    for x in $(lsblk -nrpo NAME,RM -e 7 | awk '$2 == 0 { print $1 }') \
        /dev/null "$out/not-a-card"; do
        tools/make-card --check "$x" && bad=1
    done
    tools/make-card "$out/not-a-card" && bad=1
    cmp AGENTS.md "$out/not-a-card" && [ $bad = 0 ]
}

# ---- two kernels: these need a second processor ----
# the monitor starts the nucleus, and we read the nucleus's log through it
test_two() {
    PROCESSORS=3 boots "the nucleus begins on processor 1" monitor=on &&
        grep "^nucleus: boot 1, start 1, 2 processors" \
            "out/run/test-$name/serial.txt"
}
# the nucleus writes into everything it calls free, and the monitor survives
test_two_frames() {
    PROCESSORS=2 boots "are free again" monitor=on monitor_memory=64 \
        trial=memory
    awk '/^trial memory/ { ok = $3 == $5 && $3 == $11 } END { exit !ok }' \
        "out/run/test-$name/serial.txt"
}
# the nucleus crashes, the monitor does not, and the machine does not restart
test_two_crash() {
    PROCESSORS=2 UNTIL="Everything else goes on" \
        boots "monitor: the nucleus has crashed" monitor=on trial=null &&
        planted null "writing to 10" "out/run/test-$name/serial.txt"
}
# the monitor's memory does not exist for the nucleus
test_neighbour() {
    PROCESSORS=2 UNTIL="Everything else goes on" \
        boots "monitor: the nucleus has crashed" monitor=on trial=neighbour &&
        planted neighbour "where nothing is mapped" \
            "out/run/test-$name/serial.txt"
}
# it hangs with interrupts off, and the monitor says where, more than once
test_hang() {
    PROCESSORS=3 UNTIL="end of look" boots "0 processors did not answer" \
        monitor=on trial=hang look_after=50 &&
        planted hang "(trial_hang + " "out/run/test-$name/serial.txt"
}
# A hundred times a new nucleus in the place of one that hangs, and is held and
# asked before. Each start has to report the same free memory. After 1 ms a few
# of them have not reached the loop yet, when the computer is busy.
test_restart() {
    PROCESSORS=2 UNTIL="the last one" boots "that was restart 100" \
        monitor=on monitor_memory=64 trial=hang look_after=1 restarts=100 &&
        log=out/run/test-$name/serial.txt &&
        [ "$(grep -c "held after .*, 0 processors did not" "$log")" -ge 100 ] &&
        [ "$(grep -c "^monitor: .* stands at .*(trial_hang" "$log")" -ge 90 ] &&
        [ "$(grep "frames are free" "$log" | sort -u | wc -l)" = 1 ] &&
        [ "$(grep -c "^nucleus: boot 1, start " "$log")" -ge 100 ]
}
# serves [key=value ...]: a machine that runs until the test is over. An old
# log would answer for it.
serves() {
    log=out/run/test-$name/serial.txt
    rm -rf "out/run/test-$name"
    mkdir -p "out/run/test-$name"
    KEEP=1 WAIT=60 RUN=test-$name tools/qemu.sh monitor=on "$@" >/dev/null &
    machine=$!
    trap 'kill $machine 2>/dev/null; wait $machine' EXIT
}
# This computer asks for a connection. The first thing that arrives is a frame
# to everybody, of the kind 0806: who has the address 10.0.2.15 (0a 00 02 0f)?
test_frame() {
    PROCESSORS=2 serves
    says "a network adapter, 40:54:00:12:34:56" || return 1
    curl -s -m 2 "http://$(cat "out/run/test-$name/address")/"
    says "ff ff ff ff ff ff 52 55 0a 00 02 02 08 06" && says "0a 00 02 0f"
}
# says TEXT: it appears in $log within 30 seconds
says() {
    for i in $(seq 300); do
        grep -F "$1" "$log" && return
        sleep 0.1
    done
    return 1
}
# behind a hub; pulled out, and put into another socket
test_plug() {
    BEHIND_HUB=1 PROCESSORS=2 serves
    says "a network adapter" || return 1
    RUN=test-$name UNTIL="a network adapter" tools/ask-qemu "device_del adapter"
    says "the network adapter is gone" &&
        says "no network adapter is plugged in" || return 1
    RUN=test-$name UNTIL="is gone" tools/ask-qemu \
        "device_add usb-net,id=adapter,netdev=net,bus=usb.0,port=1.2"
    for i in $(seq 300); do
        [ "$(grep -c "a network adapter, " "$log")" = 2 ] && return
        sleep 0.1
    done
    return 1
}
test_alone() { boots "there is only one processor" monitor=on; }

# this script calls itself for each of them
if [ "${1:-}" = --one ]; then
    name=$2
    began=$(date +%s%N)
    "test_$name" >"$out/$name.txt" 2>&1 && good=1 || good=0
    took=$((($(date +%s%N) - began) / 100000000))
    took=$((took / 10)).$((took % 10))
    if [ $good = 1 ]; then
        echo "ok      $name, $took s"
    else
        echo "FAILED  $name, $took s: $out/$name.txt"
        exit 1
    fi
    exit
fi
[ $# -gt 0 ] || set -- $(sed -n 's/^test_\([a-z_]*\)().*/\1/p' "$0")
printf '%s\n' "$@" | xargs -P "${AT_ONCE:-3}" -n 1 "tests/run.sh" --one
