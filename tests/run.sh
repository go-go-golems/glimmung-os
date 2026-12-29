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
# what on_arm changes, for the tests that serve both processors
QEMU=tools/qemu.sh
export NUCLEUS=out/nucleus.elf
trials=nucleus/x86_64/trials.c

# boots TEXT [key=value ...]: TEXT has to appear in the log of a run. The
# firmware's variables are new, or a crash record from an earlier run would
# change this one. boots_again keeps them.
boots() {
    rm -f "out/run/test-$name/"*variables.fd
    boots_again "$@"
}
boots_again() {
    text=$1
    shift
    RUN=test-$name $QEMU "$@" &&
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
        boot/image.c nucleus/memory/frames.c nucleus/memory/agree.c \
        lib/base/base.c \
        lib/kernel/events.c && "$out/memory"
}
# four threads write events, one reads them
test_events() {
    clang -std=gnu11 -O2 -g -Wall -Wextra -Werror -pthread -o "$out/events" \
        tests/events.c monitor/history/ring.c lib/kernel/events.c &&
        "$out/events"
}
# every frame that the nucleus calls free can be written
test_frames() {
    boots "are free again" trial=memory
    awk '/^trial memory/ { ok = $3 == $5 && $3 == $11 } END { exit !ok }' \
        "out/run/test-$name/serial.txt"
}

# planted TRIAL TEXT FILE: a report in FILE says TEXT, and tools/where finds the
# line of nucleus/x86_64/trials.c with "planted: TRIAL"
planted() {
    grep -F "$2" "$3" || return 1
    line=$(line_of "$1")
    tools/where "$3" | tee "out/run/test-$name/where.txt" | grep "$line\$"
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
# The same with several processors: the start after the crash has no trial and no
# programs, and still has to wake the others and come to its end.
test_crash_many() {
    PROCESSORS=4 survives null "writing to 10, where nothing is mapped" &&
        [ "$(grep -c "^nucleus: .* fault at" \
            "out/run/test-$name/serial.txt")" = 1 ] &&
        grep "4 processors run" "out/run/test-$name/serial.txt" &&
        grep "end of run" "out/run/test-$name/serial.txt"
}
test_record() {
    clang -std=gnu11 -g -Wall -Wextra -Werror \
        -fsanitize=address,undefined -o "$out/record" tests/crash.c \
        boot/crash.c arch/x86_64/traps_text.c lib/base/base.c && "$out/record"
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

# ---- programs, without a monitor ----
# shows DEMO: init is content, and all memory has come back
shows() {
    boots "init: $1: good" "demo=$1" || return 1
    log=out/run/test-$name/serial.txt
    ! grep "nucleus: .* fault\|I stop here" "$log" &&
        awk '/frames are free, / { before = $2 } /end of run, / { after = $5 }
            END { exit !(before && before == after) }' "$log"
}
test_replace() { shows replace && grep "version changed 100 times" \
    "out/run/test-$name/serial.txt"; }
test_wrong() { shows wrong && grep "after 999 questions the count is 1000" \
    "out/run/test-$name/serial.txt"; }
test_trouble() { shows trouble; }
# Other programs on this computer can only make it later. So one good try of three
# is enough.
test_turns() { shows turns || shows turns || shows turns; }
test_thousand() { shows thousand; }
test_fates() { shows fates; }
# the same with four processors, where everything can happen at the same time
test_many() {
    for demo in turns replace fates thousand trouble; do
        PROCESSORS=4 shows $demo && grep "4 processors run" "$log" || return 1
    done
}
# the engine answers lines, stops a loop, and survives the end of its memory
test_js() { shows js && grep "js goes on with" \
    "out/run/test-$name/serial.txt"; }
# another program in the bundle, and the same nucleus, byte for byte
test_same_nucleus() {
    cp out/card/nucleus.elf "$out/$name.elf"
    rm -rf "$out/$name-tree"
    mkdir -p "$out/$name-tree/out"
    cp -r abi arch boot js lib monitor nucleus programs runtimes services tools \
        vendor "$out/$name-tree/"
    cp -r out/sqlite out/quickjs "$out/$name-tree/out/"
    cp programs/trouble.c "$out/$name-tree/programs/newcomer.c"
    "$out/$name-tree/tools/build.sh" &&
        grep -q newcomer "$out/$name-tree/out/card/programs.bin" &&
        cmp "$out/$name.elf" "$out/$name-tree/out/card/nucleus.elf"
}

# ---- the same nucleus on AArch64, in QEMU's machine "virt" without KVM ----
# These run here, or with tools/aarch64/far.sh on a computer that has an Arm
# processor. The other far.sh has no simulator for Arm.
arm_ready() {
    PATH=$PATH:$PWD/out/arm-sim/usr/bin
    command -v qemu-system-aarch64 >/dev/null || {
        echo "no simulator for Arm: tools/aarch64/get-qemu.sh"
        return 1
    }
    # several of these tests build at the same time, and one is enough. BUILT=1:
    # tools/aarch64/far.sh has brought everything
    [ -n "${BUILT:-}" ] || flock "$out/arm-build" python3 tools/aarch64/build.py
}
# arm_shows PROCESSORS DEMO: the same as shows, on the other processor
arm_shows() {
    log=out/run/test-$name-$2/serial.txt
    PROCESSORS=$1 RUN=test-$name-$2 WAIT=60 tools/aarch64/qemu.sh "demo=$2" &&
        grep "init: $2: good" "$log" &&
        ! grep "nucleus: .* fault\|I stop" "$log" &&
        awk '/frames are free, / { before = $2 } /end of run, / { after = $5 }
            END { exit !(before && before == after) }' "$log"
}
# 28 machines, and what is in their memory afterwards
test_arm_labs() {
    arm_ready && rm -rf "$out/arm" &&
        python3 tools/aarch64/run.py --accel tcg --save "$out/arm" &&
        python3 -B tools/aarch64/test.py "$out/arm"
}
test_arm_programs() {
    arm_ready || return 1
    for demo in trouble fates wrong thousand js; do
        arm_shows 1 $demo || return 1
    done
}
# Without KVM four processors that share one lock are slow: "replace" takes two
# minutes with them. "turns" compares times, and would only measure the simulator.
test_arm_replace() { arm_ready && arm_shows 1 replace; }
test_arm_many() {
    arm_ready || return 1
    for demo in trouble fates thousand; do arm_shows 4 $demo || return 1; done
}
# The same nucleus, started by firmware and our loader from a disk
arm_starts() { # PROCESSORS SETTING...: the rest is as for qemu.sh
    count=$1
    shift
    log=out/run/test-$name/serial.txt
    UEFI=1 PROCESSORS=$count RUN=test-$name WAIT=50 tools/aarch64/qemu.sh "$@"
}
test_arm_uefi() {
    arm_ready && rm -rf "out/run/test-$name" &&
        arm_starts 1 trial=memory && grep "^nucleus: .* 10[0-9][0-9] MiB" "$log" &&
        awk '/^trial memory/ { ok = $3 == $5 && $3 == $11 } END { exit !ok }' \
            "$log" && arm_starts 4 demo=trouble &&
        grep "init: trouble: good" "$log" && grep "4 processors run" "$log"
}
# it crashes, restarts the machine, and the loader reports it, once
test_arm_crash() {
    arm_ready && rm -rf "out/run/test-$name" && arm_starts 4 trial=null &&
        grep "^loader: page fault .*writing to 10, where nothing" \
            "out/run/test-$name/crashes.txt" &&
        [ "$(grep -c "^nucleus: page fault" "$log")" = 1 ] &&
        grep "4 processors run" "$log"
}
test_arm_repeat() {
    arm_ready && rm -rf "out/run/test-$name" &&
        arm_starts 1 trial=null repeat=yes &&
        grep "it crashed too often in a row" "$log" && arm_starts 1 trial=tidy &&
        grep "^nucleus: end of run" "$log"
}
# one alarm rings unheard, and the next one has to come all the same
test_arm_late() {
    arm_ready && rm -rf "out/run/test-$name" && arm_starts 1 trial=late &&
        grep "^trial late: the second alarm came" "$log"
}
# With a USB controller behind Arm's IOMMU: the same programs, and the same tests as
# alone_services, foreign, keeps and driver_ends
arm_alone() {
    arm_ready || return 1
    rm -rf "out/run/test-$name"
    mkdir -p "out/run/test-$name"
    UEFI=1 KEEP=1 WAIT=100 RUN=test-$name PROCESSORS=3 tools/aarch64/qemu.sh \
        network=on "$@" >/dev/null &
    machine=$!
    trap 'kill $machine 2>/dev/null; wait $machine' EXIT
    log=out/run/test-$name/serial.txt
    for try in $(seq 400); do
        grep -q "${ready:-the network is there}" "$log" 2>/dev/null && return
        sleep 0.1
    done
    return 1
}
test_arm_services() { # the simulated processor needs 2 ms for each question
    arm_alone && python3 tests/services.py \
        "$(cat "out/run/test-$name/web-address")" 4000
}
test_arm_foreign() {
    ready="was refused the address" arm_alone usb=foreign &&
        grep "nucleus: device 0.* was refused the address" "$log"
}
# The device names a line that it does not have. Nothing happens, and it goes on.
test_arm_bell() {
    arm_alone usb=bell && grep "shall write to fee00040" "$log" &&
        ! grep "fault\|machine check\|nobody asked" "$log"
}
test_arm_driver_ends() {
    arm_alone usb=short; # it may end before it has said that
    python3 tests/driver-ends.py "$(cat "out/run/test-$name/web-address")" "$log"
}
test_arm_keeps() {
    arm_ready || return 1
    rm -f "$out/$name.img"
    CARD=out/arm64/card tools/make-card "$out/$name.img" || return 1
    UEFI=1 QEMU=tools/aarch64/qemu.sh python3 tests/keeps.py "$out/$name.img" \
        "test-$name"
}
# The full monitor. These are its tests for x86-64, further down in this file.
on_arm() {
    arm_ready || return 1
    export UEFI=1 CARD=out/arm64/card NUCLEUS=out/arm64/card/nucleus.elf
    QEMU=tools/aarch64/qemu.sh
    trials="nucleus/aarch64/trials.c nucleus/aarch64/trials.S"
    "$@"
}
test_arm_two() { on_arm test_two; }
test_arm_two_frames() { on_arm test_two_frames; }
test_arm_two_crash() { on_arm test_two_crash; }
test_arm_neighbour() { on_arm test_neighbour; }
test_arm_hang() { on_arm test_hang; }
test_arm_restart() { on_arm test_restart; }
test_arm_lossy() { on_arm test_lossy; }
test_arm_large() { on_arm test_large; }
test_arm_repair() { on_arm test_repair; }
test_arm_history() { on_arm test_history; }
test_arm_sql() { on_arm test_sql; }
# with as much memory as on x86-64: a run has to be over before the next one begins
test_arm_full() { MEMORY=512 on_arm test_full; }
test_arm_kept() { on_arm test_kept; }
test_arm_card_full() { on_arm test_card_full; }
test_arm_layout() { on_arm test_layout; }
test_arm_key() { on_arm test_key; }
test_arm_plug() { on_arm test_plug; }
test_arm_card_plug() { on_arm test_card_plug; }
test_arm_busy() { on_arm test_busy; }
test_arm_hold_two() { on_arm test_hold_two; }
test_arm_monitor_iommu() { on_arm test_monitor_iommu; }
test_arm_keeps_monitor() { on_arm keeps monitor; }
test_arm_alone() { on_arm test_alone; }
test_arm_page() { on_arm test_page; }
# A processor that hears nothing cannot be taken away here. The monitor says so, and
# the restart of the machine that it offers does work.
test_arm_deaf() {
    PROCESSORS=2 on_arm serves trial=deaf
    log=out/run/test-$name/serial.txt
    for try in $(seq 100); do
        grep "no signal arrives here" "$log" && break
        sleep 0.1
    done
    glim freeze | grep "processor 1 of the nucleus: does not answer" &&
        glim start trial=tidy 2>&1 | grep "does not let go" || return 1
    glim reset
    for try in $(seq 200); do
        [ "$(grep -c "no signal arrives here" "$log")" = 2 ] && return
        sleep 0.1
    done
    return 1
}
# Only arch/*.h may ask which processor this is
test_one_place() {
    ! grep -rnE '__(x86_64|aarch64|amd64|arm)__|_M_X64' --include='*.[chS]' \
        abi arch boot lib monitor nucleus programs runtimes services |
        grep -v '^arch/[a-z]*\.h:'
}

# ---- two kernels: these need a second processor ----
# the way of one request, and who is there at this moment
test_programs() {
    PROCESSORS=2 serves demo=stay
    says=out/run/test-$name/says.txt
    glim state && glim sql "select name, state from processes
        where number is not null" >"$says"
    glim again demo=fates && sleep 0.5 &&
        glim sql "select group_concat(event) as way from (select event
            from events where run = 2 and a = (select min(a) from events
            where run = 2 and event = 'fate') and event in
            ('send', 'took', 'reply', 'fate') order by seq)" >>"$says"
    cat "$says"
    [ "$(grep -c "^trouble *ready" "$says")" = 2 ] &&
        grep "^init *waits" "$says" && grep "^send,took,fate$" "$says"
}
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

# ---- the monitor over the network ----
# A machine that runs until the test is over. glim waits until it answers.
serves() {
    rm -rf "out/run/test-$name"
    mkdir -p "out/run/test-$name"
    KEEP=1 WAIT=60 RUN=test-$name $QEMU monitor=on "$@" >/dev/null &
    machine=$!
    trap 'kill $machine 2>/dev/null; wait $machine' EXIT
}
glim() { RUN=test-$name tools/glim "$@"; }
command -v sqlite3 >/dev/null || sqlite3() { # DATABASE STATEMENTS, for a computer without it
    python3 -c 'import sqlite3, sys
db = sqlite3.connect(sys.argv[1])
for statement in sys.argv[2].split(";"):
    for row in db.execute(statement):
        print(*row, sep="|")' "$@"
}
# the line of the trials with "planted: TRIAL", as glim prints it
line_of() {
    grep -Hn "planted: $1 " $trials | cut -d: -f1,2
}

# it hangs with interrupts off, and the monitor says where, more than once
test_hang() {
    PROCESSORS=3 serves trial=hang
    says=out/run/test-$name/says.txt
    # our first question can come before it has got there
    for try in $(seq 20); do
        glim freeze | grep "stands at .*trial_hang" && break
        glim continue
    done
    glim continue
    glim freeze >"$says" && glim continue >>"$says" && glim freeze >>"$says" &&
        [ "$(grep -c "stands at .*$(line_of hang)\$" "$says")" = 2 ] &&
        grep "processor 2 of the nucleus: not started" "$says"
}
# It has erased its table of traps. An interrupt would restart the machine, so it
# is refused, and another nucleus can still take its place.
test_deaf() {
    PROCESSORS=2 serves trial=deaf
    for try in $(seq 50); do
        glim log | grep "the table of traps is empty" && break
        sleep 0.1
    done
    glim freeze 2>&1 | grep "its table of traps is damaged" &&
        glim start trial=hang | grep "start 2 of boot 1" || return 1
    for try in $(seq 20); do
        glim freeze | grep "stands at .*trial_hang" && return
        glim continue
    done
    return 1
}
# A hundred times a new nucleus in the place of one that hangs, and is held and
# asked before. Each start has to report the same free memory.
test_restart() {
    PROCESSORS=2 serves monitor_memory=64 trial=hang
    glim state || return 1
    at=http://$(cat "out/run/test-$name/address")
    post() { curl -sf -m 5 -X POST -H "Glimmung-Key: $(cat out/key)" "$at/$1"; }
    for i in $(seq 100); do
        # a new nucleus needs a moment until it hangs
        for try in $(seq 20); do
            post freeze >"$out/restart-held.txt"
            grep -m1 '"name": "trial_hang + ' "$out/restart-held.txt" && break
            post continue >/dev/null
        done
        post nucleus >/dev/null
    done >"$out/restart-says.txt"
    [ "$(wc -l <"$out/restart-says.txt")" = 100 ] &&
        glim state | grep "start 101 of" || return 1
    log=out/run/test-$name/serial.txt
    [ "$(grep "frames are free" "$log" | sort -u | wc -l)" = 1 ] &&
        [ "$(grep -c "^nucleus: boot 1, start " "$log")" = 101 ]
}
# Every tenth message is lost. A file goes there and comes back, and it is still
# a nucleus that runs. With fewer losses, a file of some megabytes does.
test_lossy() {
    PROCESSORS=2 serves "lose=${1:-10}"
    { cat $NUCLEUS; head -c "${2:-100000}" /dev/urandom; } \
        >"$out/$name.elf"
    glim start "$out/$name.elf" | grep "start 2 of" &&
        glim file "$out/$name-back.elf" &&
        cmp "$out/$name.elf" "$out/$name-back.elf"
}
test_large() { test_lossy 200 12000000; }
# a crash, then another trial of the same nucleus, without a restart
test_repair() {
    PROCESSORS=2 serves trial=null
    glim state | grep "crashed at .*$(line_of null)\$" &&
        glim start trial=breakpoint | grep "start 2 of .*running" &&
        sleep 0.2 && glim log | grep "and on it goes"
}
# Two runs, and what the second one did differently: it keeps one of 100 frames.
# Then a crash. All of it is still there in the file that we fetch.
test_history() {
    PROCESSORS=2 serves trial=tidy
    says=out/run/test-$name/says.txt
    db=out/run/test-$name/history.db
    glim start trial=leak | grep "start 2 of" || return 1
    sleep 0.3
    kept=$(glim sql "select a from events where run = 2 and event = 'take'
        except select a from events where run = 2 and event = 'give'" |
        sed -n 2p)
    glim differences >"$says"
    # and that is the only page which is out at this moment
    glim sql "select address, use from frames where use = 'given out'" |
        sed 1d >>"$says"
    glim again trial=null | grep "start 3 of" && sleep 0.3 &&
        glim history "$db" || return 1
    cat "$says"
    grep "give .*give *$(printf %x "$kept") " "$says" &&
        [ "$(grep "given out" "$says" | tr -s ' ')" = "$kept given out" ] &&
        sqlite3 "$db" "pragma integrity_check;
            select count(*) from events where run < 3;
            select group_concat(coalesce(why, 'runs')) from runs;
            select substr(name, 1, 10) from places where depth = 0;
            select sum(lost), group_concat(settings) from runs" |
        tr '\n' ' ' | tee "$says" &&
        grep "^ok 407 replaced,replaced,crashed [a-z]*_null 0|" "$says" &&
        grep "|monitor=on trial=tidy,trial=leak monitor=on,trial=null " "$says"
}
# What a statement must not do, and what happens if SQLite itself fails
test_sql() {
    PROCESSORS=2 serves trial=tidy
    glim state || return 1
    at=http://$(cat "out/run/test-$name/address")/sql
    post() {
        curl -s -m 9 -H "Glimmung-Key: $(cat out/key)" --data-binary "$1" "$at"
    }
    refused() { post "$1" | grep "$2"; }
    [ "$(curl -s -o /dev/null -w "%{http_code}" -d "select 1" "$at")" = 403 ] &&
        refused "delete from events" "not authorized" &&
        refused "drop table runs" "not authorized" &&
        refused "begin" "not authorized" &&
        refused "attach 'x' as y" "not authorized" &&
        refused "pragma writable_schema = 1" "not authorized" &&
        refused "select 1; select 2" "one statement" &&
        refused "selekt" "syntax error" && refused " " "no statement" &&
        refused "with recursive c(x) as (select 1 union all select x + 1
            from c) select count(*) from c" "interrupted" &&
        post "select 1.5 * 2, x'00ff', 1 << 62, null, 'a\"b'" |
            grep -F '[3.0, "00ff", "4611686018427387904", null, "a\"b"]' &&
        post "select a.seq from events a, events b" | grep '"more": true' &&
        glim start trial=tidy | grep "start 2 of" &&
        refused "select fail()" "has destroyed it" &&
        glim state | grep "start 2 of .*running" &&
        glim sql "select count(*) as n from events" | grep "^204\$" &&
        grep "The history begins again" "out/run/test-$name/serial.txt"
}
# A small database, and more events than fit: the oldest go, the newest stay
test_full() {
    PROCESSORS=2 serves monitor_memory=64 trial=memory
    glim state || return 1
    at=http://$(cat "out/run/test-$name/address")
    for i in $(seq 49); do
        curl -sf -m 5 -o "$out/$name-state.txt" -X POST \
            -H "Glimmung-Key: $(cat out/key)" "$at/nucleus" || return 1
        sleep 0.03
    done
    sleep 0.5
    glim sql "select r.run, lost, count(e.seq) as n, max(e.seq) as last
        from runs r left join events e using (run) group by r.run" |
        tee "$out/$name-runs.txt"
    awk 'NR > 1 { runs++; if (!$3) empty++; else if (!first) first = NR }
        { before = last; last = $4 }
        END { exit last != before || last < 200000 || runs != 50 || !empty ||
            first != empty + 2 }' \
        "$out/$name-runs.txt" &&
        glim sql "pragma integrity_check" | grep ok &&
        # with thousands of events in each run, this once took too long
        glim differences >"$out/$name-says.txt" 2>&1 &&
        grep "of run 50 were overwritten" "$out/$name-says.txt" &&
        ! grep "history: " "out/run/test-$name/serial.txt"
}
# a card that loses its power 5000 times, with the code of the monitor; and does
# the test notice a card that lies, or a file that knows only one size?
test_powercut() {
    clang -std=gnu11 -O2 -g -Wall -Wextra -Wno-unused-parameter -no-pie \
        -o "$out/powercut" tests/powercut.c lib/store/files.c \
        monitor/history/system.c lib/base/base.c out/sqlite/sqlite3.o &&
        "$out/powercut" 500 && "$out/powercut" 100 1 && "$out/powercut" 100 2
}
# is our part of a card found, and every damaged card refused?
test_marks() {
    clang -std=gnu11 -O2 -g -Wall -Wextra -Wno-unused-parameter \
        -o "$out/marks" tests/marks.c monitor/history/card.c \
        lib/usb/part.c lib/base/base.c &&
        rm -f "$out/marks.img" && tools/make-card "$out/marks.img" &&
        "$out/marks" "$out/marks.img"
}
# The machine loses its power, and the next one still knows the runs from before.
# Then the card is taken out and put back, and another computer reads it.
test_kept() {
    rm -f "$out/kept.img" "$out/kept.db"
    tools/make-card "$out/kept.img" || return 1
    on_card() {
        for try in $(seq 80); do
            glim sql "select count(*) as n from kept.events" 2>/dev/null |
                grep "^$1\$" && return
            sleep 0.1
        done
        return 1
    }
    log=out/run/test-$name/serial.txt
    (
        PROCESSORS=2 DISK=$out/kept.img serves trial=tidy
        on_card 204 && glim start trial=leak | grep "start 2 of" && on_card 407
    ) || return 1
    # its firmware remembers nothing either, so this is boot 1 again
    PROCESSORS=2 DISK=$out/kept.img serves trial=tidy
    on_card 611 && glim sql "select run, start, why from runs" >"$out/kept-says.txt"
    glim differences >>"$out/kept-says.txt"
    tail -n +2 "$out/kept-says.txt" | head -3 | tr -s ' \n' ' ' |
        grep "1 1 replaced 2 2 3 1" && grep "give .*give" "$out/kept-says.txt" ||
        return 1
    RUN=test-$name UNTIL="card as well" tools/ask-qemu "eject -f card"
    glim again trial=leak | grep "start 2 of" || return 1
    for try in $(seq 50); do
        grep "only in memory" "$log" && break
        sleep 0.1
    done
    glim sql "select max(run) as n from runs" | grep "^4\$" || return 1
    RUN=test-$name UNTIL="only in memory" tools/ask-qemu \
        "change card $out/kept.img raw"
    on_card 814 && kill $machine && wait $machine
    tools/read-card "$out/kept.img" "$out/kept.db" |
        grep "4 runs with 814 events. SQLite says about it: ok" &&
        ! grep "I stop here\|fault" "$log"
}
# A card with little room, 17 MiB for the database: the oldest events go, and
# saving never stops. Each run brings about 10,000 events; the others it writes
# too fast for the monitor.
test_card_full() {
    rm -f "$out/$name.img"
    HISTORY_MIB=33 tools/make-card "$out/$name.img" || return 1
    PROCESSORS=2 DISK=$out/$name.img serves trial=memory
    glim state || return 1
    at=http://$(cat "out/run/test-$name/address")
    for i in $(seq 129); do
        curl -sf -m 5 -o "$out/$name-state.txt" -X POST \
            -H "Glimmung-Key: $(cat out/key)" "$at/nucleus" || return 1
        sleep 0.03
    done
    ask="select (select max(seq) from kept.events where run = 130) =
          (select max(seq) from main.events where run = 130) as whole,
        (select count(*) from kept.events) as n,
        (select count(*) from main.events) as m,
        (select count(*) from kept.runs) as runs"
    for try in $(seq 50); do
        glim sql "$ask" | tee "$out/$name-says.txt" | grep "^1 " && break
        sleep 0.1
    done
    # the last run is complete, and the card has less than the memory
    awk 'NR == 2 { print; exit !($1 && $2 < $3 && $4 == 130) }' \
        "$out/$name-says.txt" &&
        glim sql "pragma kept.integrity_check" | grep ok &&
        ! grep "only in memory\\|history: " "out/run/test-$name/serial.txt"
}
# It was built with other headers than the monitor, so the monitor would read
# wrong fields.
test_layout() {
    PROCESSORS=2 serves
    python3 tests/other-layout.py $NUCLEUS "$out/$name.elf"
    glim start "$out/$name.elf" 2>&1 | grep "built with other headers" &&
        glim state | grep "start 1 of .*running"
}
# nobody without the key, no broken nucleus, nothing for pages from elsewhere
test_key() {
    PROCESSORS=2 serves
    glim state || return 1
    at=http://$(cat "out/run/test-$name/address")
    says() { curl -s -m 5 -o /dev/null -w "%{http_code}" "$@"; }
    key="Glimmung-Key: $(cat out/key)"
    [ "$(says "$at/")" = 200 ] && [ "$(says "$at/state")" = 403 ] &&
        [ "$(says -H "Glimmung-Key: 0" "$at/state")" = 403 ] &&
        [ "$(says -H "${key%?}" "$at/state")" = 403 ] &&
        [ "$(says -H "${key}0" "$at/state")" = 403 ] &&
        [ "$(says -H "$key" "$at/state")" = 200 ] &&
        [ "$(says -H "$key" "$at/nothing")" = 404 ] &&
        [ "$(says -H "$key" -X POST "$at/state")" = 405 ] &&
        [ "$(says -H "$key" --data-binary @AGENTS.md "$at/nucleus")" = 409 ] &&
        ! curl -si -m 5 -X OPTIONS -H "Origin: http://example.com" "$at/state" |
            grep -i "access-control" &&
        glim state | grep "start 1 of .*running"
}
# the adapter is behind a hub, is pulled out, and comes back
test_plug() {
    BEHIND_HUB=1 PROCESSORS=2 serves
    glim state || return 1
    RUN=test-$name UNTIL="the network is there" tools/ask-qemu \
        "device_del adapter"
    log=out/run/test-$name/serial.txt
    for i in $(seq 150); do
        grep "no network adapter" "$log" && break
        sleep 0.1
    done
    grep "the network adapter is gone" "$log" || return 1
    RUN=test-$name UNTIL="is gone" tools/ask-qemu \
        "device_add usb-net,id=adapter,netdev=net,bus=usb.0,port=1.2"
    glim state | grep "start 1 of .*running"
}
# The same with a card in use, which is at the same controller. Each start of the
# controller takes the card away as well, and it has to come back.
test_card_plug() {
    rm -f "$out/$name.img"
    tools/make-card "$out/$name.img" || return 1
    export DISK=$out/$name.img
    test_plug || return 1
    for try in $(seq 30); do
        glim sql "select max(seq) as n from kept.events" | grep "^[1-9]" && break
        sleep 0.1
    done
    [ "$(grep -c "the history is on the card as well" \
        "out/run/test-$name/serial.txt")" -ge 2 ] &&
        glim sql "pragma kept.integrity_check" | grep ok
}
# it says so, and does not wait for a second one
# Two uploads at the same time: the second one is refused, and the first one is
# not damaged.
test_busy() {
    PROCESSORS=2 serves
    glim state || return 1
    key="Glimmung-Key: $(cat out/key)"
    at=http://$(cat "out/run/test-$name/address")/nucleus
    { cat $NUCLEUS; head -c 3000000 /dev/urandom; } >"$out/$name.elf"
    curl -s -m 20 --limit-rate 1500k -H "$key" -o "$out/$name-first.txt" \
        --data-binary @"$out/$name.elf" "$at" &
    first=$!
    sleep 0.7
    [ "$(curl -s -m 5 -o /dev/null -w "%{http_code}" -H "$key" \
        --data-binary @$NUCLEUS "$at")" = 413 ] || return 1
    wait $first && grep '"start": 2' "$out/$name-first.txt" &&
        glim file "$out/$name-back.elf" &&
        cmp "$out/$name.elf" "$out/$name-back.elf"
}
# the page for a browser. PICTURES names a folder for pictures of it.
test_page() {
    PROCESSORS=3 serves trial=hang
    glim state && node tests/page.mjs \
        "$(cat "out/run/test-$name/address")" ${PICTURES:+"$PICTURES"}
}
# services in JavaScript over HTTP, and everything that can go wrong with them
test_services() {
    PROCESSORS=2 serves
    for try in $(seq 100); do
        [ -s "out/run/test-$name/web-address" ] && break
        sleep 0.1
    done
    python3 tests/services.py "$(cat "out/run/test-$name/web-address")"
}
test_services_many() {
    PROCESSORS=5 serves
    glim state && python3 tests/services.py \
        "$(cat "out/run/test-$name/web-address")" &&
        ! grep "nucleus: .*fault\|I stop here" "out/run/test-$name/serial.txt"
}
# ---- without a monitor: the USB driver is a program behind an IOMMU ----
runs_alone() {
    rm -rf "out/run/test-$name"
    mkdir -p "out/run/test-$name"
    KEEP=1 WAIT=60 RUN=test-$name PROCESSORS=3 tools/qemu.sh network=on "$@" \
        >/dev/null &
    machine=$!
    trap 'kill $machine 2>/dev/null; wait $machine' EXIT
    for try in $(seq 100); do
        [ -s "out/run/test-$name/web-address" ] && break
        sleep 0.1
    done
}
test_alone_services() {
    runs_alone
    python3 tests/services.py "$(cat "out/run/test-$name/web-address")"
}
# It gives the controller addresses that belong to others. The IOMMU refuses them.
test_foreign() {
    runs_alone usb=foreign
    for try in $(seq 200); do
        grep "nucleus: device 0.* was refused the address" \
            "out/run/test-$name/serial.txt" && break
        sleep 0.1
    done
    grep "refused the address 1000" "out/run/test-$name/serial.txt" &&
        ! grep "nucleus: .*fault" "out/run/test-$name/serial.txt"
}
# The controller names an interrupt that is not its own. The IOMMU refuses it. (The
# older way, usb=interrupt, is only refused by the laptop.)
test_no_interrupt() {
    runs_alone usb=line
    says=out/run/test-$name/serial.txt
    for try in $(seq 200); do
        grep "was refused an interrupt" "$says" && break
        sleep 0.1
    done
    grep "refused an interrupt, reason 22" "$says" &&
        RUN=test-$name timeout 20 tools/glim services |
        grep "counter .*serves" && ! grep "nucleus: .*fault\|crashed" "$says"
}
# The laptop's controller causes interrupts in the older way, MSI.
test_older_interrupts() {
    CONTROLLER=nec-usb-xhci,msix=off runs_alone
    RUN=test-$name timeout 20 tools/glim services | grep "counter .*serves" &&
        python3 tests/services.py "$(cat "out/run/test-$name/web-address")"
}
# While nobody asks, the driver sleeps. It looks at the adapter once a second.
test_quiet() {
    runs_alone usb=count
    for try in $(seq 300); do
        [ "$(grep -c "usb: woken" "out/run/test-$name/serial.txt")" = 2 ] &&
            break
        sleep 0.1
    done
    grep "usb: woken" "out/run/test-$name/serial.txt" | tee "$out/$name-says.txt" |
        tail -1 | awk '$3 > 0 && $3 < 100 { good = 1 } END { exit !good }'
}
# The hardware reports that it is broken, while a program runs
test_machine_check() {
    # An earlier run has left a log that says at once that programs run, and maybe a
    # simulator that still listens.
    rm -rf "out/run/test-$name"
    PROCESSORS=1 KEEP=1 WAIT=15 RUN=test-$name tools/qemu.sh demo=stay \
        >/dev/null &
    machine=$!
    trap 'kill $machine 2>/dev/null; wait $machine' EXIT
    for try in $(seq 100); do
        grep "run programs" "out/run/test-$name/serial.txt" && break
        sleep 0.1
    done
    RUN=test-$name UNTIL="run programs" tools/ask-qemu \
        "mce 0 0 0xb200000000000000 0x4 0 0"
    for try in $(seq 100); do
        grep "nucleus: machine check" "out/run/test-$name/serial.txt" && return
        sleep 0.1
    done
    return 1
}
# The unit of the laptop has four levels of tables, others have three.
test_three_levels() {
    LEVELS=3 runs_alone
    RUN=test-$name timeout 20 tools/glim services | grep "counter .*serves"
}
# As on the laptop: the monitor drives the USB controller itself, and the nucleus
# switches the unit on. A new nucleus finds it on, again and again.
test_monitor_iommu() {
    PROCESSORS=3 serves iommu=on
    glim state || return 1
    at=http://$(cat "out/run/test-$name/address")
    for i in $(seq 10); do
        curl -sf -m 5 -X POST -H "Glimmung-Key: $(cat out/key)" \
            "$at/nucleus" >/dev/null || return 1
        for try in $(seq 50); do
            RUN=test-$name timeout 5 tools/glim services 2>/dev/null |
                grep "counter .*serves" && continue 2
            sleep 0.1
        done
        return 1
    done
    ! grep "no program gets a device\|refused\|fault" \
        "out/run/test-$name/serial.txt"
}
# The driver ends again and again in the middle of its work. Each time its memory
# goes to others, and none of them is damaged.
test_driver_ends() {
    runs_alone usb=short
    python3 tests/driver-ends.py "$(cat "out/run/test-$name/web-address")" \
        "out/run/test-$name/serial.txt"
}
# settings and installed services on the card, with the power taken away
keeps() {
    rm -f "$out/$name.img"
    tools/make-card "$out/$name.img" || return 1
    QEMU=$QEMU python3 tests/keeps.py "$out/$name.img" "test-$name" "$@"
}
test_keeps() { keeps; }
test_keeps_monitor() { keeps monitor; }
# two processors that run programs are held at the same time, again and again
test_hold_two() {
    PROCESSORS=3 serves demo=stay
    glim state || return 1
    for try in $(seq 20); do
        glim freeze >"$out/$name-says.txt" && glim continue >/dev/null || return 1
        [ "$(grep -c "of the nucleus: held" "$out/$name-says.txt")" = 2 ] ||
            return 1
    done
    cat "$out/$name-says.txt"
    # both programs have gone on
    glim sql "select min(us) > 100000 as good, count(*) as n from processes
        where name = 'trouble'" | grep "^1 *2$"
}
# the part of them that is only JavaScript, under node
test_host() { node tests/host.mjs; }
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
