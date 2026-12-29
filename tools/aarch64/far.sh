#!/bin/sh
# far.sh HOST [NAME ...] — the tests arm_* on HOST, a computer with an Arm
# processor that ssh reaches. It needs no compiler: what we build here is copied to
# ~/glimmung-kvm there, and tools/aarch64/get-qemu.sh has put a simulator into
# out/arm-sim of that folder.
#
# The programs run on its processor, under KVM. CPU=cortex-a72 asks for the
# simulated processor instead. ON is the list of its cores to use (KVM wants cores
# of one kind), and AT_ONCE the number of tests that run at the same time.
set -eu
cd "$(dirname "$0")/../.."
[ $# -gt 0 ] || { sed -n '2,10p' "$0"; exit 1; }
host=$1
shift
[ $# -gt 0 ] || set -- $(sed -n 's/^test_\(arm_[a-z_]*\)().*/\1/p' tests/run.sh)
nice python3 tools/aarch64/build.py
rsync -a -S -R AGENTS.md tests tools js services nucleus out/arm64 \
    $(ls -t out/symbols/*.elf | head -4) \
    "$host:glimmung-kvm/"
ssh "$host" "cd glimmung-kvm && umask 077
    for key in key web-key; do
        [ -s out/\$key ] || od -An -N16 -tx1 /dev/urandom | tr -d ' \n' >out/\$key
    done
    export PATH=\$PATH:/usr/sbin:\$PWD/out/arm-sim/usr/bin BUILT=1 CPU=${CPU:-}
    export LD_LIBRARY_PATH=\$PWD/out/arm-sim/usr/lib/aarch64-linux-gnu
    AT_ONCE=${AT_ONCE:-4} taskset -c ${ON:-5-9,15-19} tests/run.sh $* && exit
    for name in $*; do
        grep -q . out/tests/\$name.txt && echo \"== \$name\" &&
            tail -n 12 out/tests/\$name.txt
    done
    exit 1"
