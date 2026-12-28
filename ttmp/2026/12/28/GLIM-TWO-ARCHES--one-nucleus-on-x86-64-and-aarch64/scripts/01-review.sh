#!/bin/bash
# 01-review.sh TREE — DeepSeek 4.1 Flash reads pull request 1 in four parts at the
# same time. TREE is a checkout of its last commit, 4a0c7cd. Results: sources/.
# ONLY=1: just the two parts whose first answer broke off.
set -eu
to=$(cd "$(dirname "$0")/../sources" && pwd)
cd "$1"
ask() {
    name=$1 text=$2
    shift 2
    for f; do printf '\n===== %s\n' "$f"; cat -n "$f"; done |
        timeout 900 pi -p --model lunaroute/deepseek-4.1-flash --no-session \
            --no-tools --no-context-files "$text" \
            >"$to/review-$name.txt" 2>"$to/review-$name.err"
}
rule='You review a pull request that adds an AArch64 port to a small teaching
kernel. The complete files are on stdin, with line numbers. Report only defects
that you can show: file:line, the exact state or sequence that goes wrong, what
happens then, and a fix. Say for each whether an emulator without caches (QEMU
TCG) would hide it. Separate "certain" from "needs checking". No style remarks,
no praise. Most severe first.'
[ -s "$to/review-kernel.txt" ] || # its first answer was cut off
    ask kernel "$rule Look at boot order, caches and barriers with the MMU off and
on, GICv3, PSCI, exception entry, page table attributes and the device tree
parser." arch/aarch64/{entry.S,main.c,map.c,tables.h,arm.h,psci.h} &
ask traps "$rule Look at exception entry and exit, the GICv3 registers, the timer,
and what happens if a fault comes during a fault." arch/aarch64/{traps.*,irq.*,smp.c,arm.h,virt.c} &
[ -n "${ONLY:-}" ] || ask monitor "$rule Two kernels share a machine here: look at what one reads while
the other writes, at mismatched memory attributes, and at trust in foreign
memory." arch/aarch64/partition.? arch/aarch64/tables.h arch/aarch64/entry.S \
    arch/aarch64/arm.h monitor/aarch64/* &
[ -n "${ONLY:-}" ] || ask shared "$rule This is the code that x86-64 and AArch64 share after the change.
Look for behaviour that changed on x86-64, for tests in the kernel that know the
processor, and for conditions that will rot." lib/base/base.c lib/kernel/*.c \
    nucleus/main.c nucleus/trials.? nucleus/memory/* boot/bootinfo.h &
[ -n "${ONLY:-}" ] || ask tools "$rule These are the build, the test runner and the offline checks. Look
for checks that pass although the kernel is wrong, races, and portability." \
    tools/aarch64/*.py arch/aarch64/link.ld &
wait
wc -c "$to"/review-*
