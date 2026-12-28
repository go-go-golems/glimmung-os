#!/bin/sh
# far.sh COMMAND… — runs a command in a copy of this folder on another computer, uu,
# which has 32 threads. For whole test runs, so that the desk computer stays free:
#
#   tools/far.sh tools/build.sh
#   tools/far.sh tests/run.sh [NAME…]     builds first; AT_ONCE=8 is the default
#
# out/ is never sent: it holds keys. That computer makes its own. The results of the
# tests come back into out/far/. Compiler, simulator and node are those that the
# earlier project has installed there, and turn.sh is its queue, because other work
# runs there as well. Its processor is from AMD. The tests page and history need a
# browser and sqlite3, and stay here (tools/careful.sh).
set -eu
cd "$(dirname "$0")/.."
far=${FAR:-uu}
# COPY=NAME: a second copy, for work beside a long test run
there=glimmung-build/${COPY:-$(basename "$PWD")}
way="ssh -o BatchMode=yes -o ConnectTimeout=20 -o ServerAliveInterval=20"
[ $# -gt 0 ] || { sed -n '2,14p' "$0"; exit 1; }
$way "$far" "mkdir -p $there"
rsync -a --delete -e "$way" --exclude=/out --exclude=/.git --exclude=/ttmp \
    --exclude=/reports --exclude=/reader --exclude=/.claude ./ "$far:$there/"
build=
case $1 in tests/*) build="tools/build.sh >/dev/null &&" ;; esac
status=0
$way "$far" "cd $there && export AT_ONCE=${AT_ONCE:-8} \
    FIRMWARE=\$HOME/f12-build/sim/OVMF \
    PATH=/usr/lib/llvm-18/bin:\$HOME/ctk-uu/opt/node-v24.18.0-linux-x64/bin:\$HOME/f12-build/sim/bin:/usr/sbin:\$PATH &&
    ~/f12-build/turn.sh small timeout ${LIMIT:-1200} sh -c '$build $*'" ||
    status=$?
mkdir -p out/far
rsync -a -e "$way" --include='*.txt' --exclude='*' \
    "$far:$there/out/tests/" out/far/ 2>/dev/null || true
exit $status
