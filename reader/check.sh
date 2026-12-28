#!/bin/sh
# check.sh — all tests of the reader, side by side, in about ten seconds:
#
#   SHORT=1 tools/careful.sh reader/check.sh [FOLDER FOR PICTURES]
cd "$(dirname "$0")/.." || exit 1
export PYTHONDONTWRITEBYTECODE=1 NODE_NO_WARNINGS=1
python3 reader/test_store.py & a=$!
python3 reader/test_names.py & b=$!
node reader/test_text.mjs & c=$!
node reader/test_browser.mjs "$@" & d=$!
bad=0
for test in $a $b $c $d; do wait "$test" || bad=1; done
exit $bad
