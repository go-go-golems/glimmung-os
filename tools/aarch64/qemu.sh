#!/bin/sh
# qemu.sh — start what tools/aarch64/build.py has built, in QEMU's machine "virt".
#
#   tools/aarch64/qemu.sh [key=value ...]     the same words as for tools/qemu.sh
#
# The simulator ends when the log says "end of run", or what UNTIL says instead, or
# after WAIT seconds (20). The log is shown and stays in out/run/NAME/serial.txt.
# NAME is $RUN or "arm". Runs with different names can go on at the same time.
# PROCESSORS is 1 to 4. MORE has further options for the simulator.
#
# If no simulator for Arm is installed, the one of tools/aarch64/get-qemu.sh is
# taken.
set -eu
cd "$(dirname "$0")/../.."
PATH=$PATH:$PWD/out/arm-sim/usr/bin
run=out/run/${RUN:-arm}
log=$run/serial.txt
mkdir -p "$run"
: >"$log"
accel="tcg -cpu cortex-a72"
[ "$(uname -m)" = aarch64 ] && [ -w /dev/kvm ] && accel="kvm -cpu host"
# without quotes: the options are words
qemu-system-aarch64 -machine virt,gic-version=3 -accel $accel \
    -m 256M -smp "${PROCESSORS:-1}" -display none -nodefaults -nic none \
    -monitor none -no-reboot -serial "file:$log" -kernel out/arm64/Image \
    -initrd out/arm64/programs.bin -append "$*" ${MORE:-} \
    </dev/null 2>"$run/qemu.txt" &
machine=$!
# KILL, because a guest that faults in a loop keeps this simulator from hearing TERM
trap 'kill -9 $machine 2>/dev/null || true; wait $machine 2>/dev/null || true' EXIT
tries=$((${WAIT:-20} * 20)) good=1
while [ $tries -gt 0 ]; do
    if grep -qF "${UNTIL:-end of run}" "$log"; then
        good=0
        break
    fi
    kill -0 $machine 2>/dev/null || break
    sleep 0.05
    tries=$((tries - 1))
done
sleep 0.05 # the rest of the line
cat "$log" "$run/qemu.txt"
[ $good = 0 ] || echo "qemu.sh: the log does not say \"${UNTIL:-end of run}\""
exit $good
