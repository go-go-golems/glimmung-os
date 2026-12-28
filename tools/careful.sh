#!/bin/sh
# careful.sh COMMAND… — for what has to run on this computer: a simulator, a
# test program, a browser without a window. One at a time for everybody who works
# here, at the lowest priority, on two processors, with ${MEM:-6G} of memory. What
# needs more is ended by the kernel, and not the desk of the person who sits here
# (26 December 2026, 00:54: seven agents, several whole builds at once, no memory
# left). A program that stays in the background keeps the turn until it ends.
# SHORT=1: a second turn beside a long one, for a check of 5 minutes at most with 3G,
# such as a browser. Both together stay below the same 12G and two and a half processors.
[ $# -gt 0 ] || { sed -n '2,9p' "$0"; exit 1; }
lock=${XDG_RUNTIME_DIR:-/tmp}/f12-careful.lock
if [ -n "${SHORT:-}" ]; then
    lock=${XDG_RUNTIME_DIR:-/tmp}/f12-careful-short.lock
    MEM=3G
    set -- timeout 300 "$@"
fi
exec 9>"$lock"
flock -w "${WAIT_TURN:-900}" 9 || {
    echo "careful.sh: somebody else has had the turn for a long time:" >&2
    systemctl --user list-units --type=scope --no-legend 'f12-*' >&2
    exit 1
}
systemctl --user set-property --runtime f12.slice MemoryMax=12G \
    MemorySwapMax=0 TasksMax=600 CPUQuota=250% 2>/dev/null
exec systemd-run --user --scope -q --slice=f12.slice --unit="f12-$$" \
    -p MemoryMax="${MEM:-6G}" -p MemorySwapMax=0 -p TasksMax=400 \
    nice -n 19 "$@"
