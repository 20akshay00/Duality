#!/usr/bin/env bash
# The PC host's replays, end to end (run by tools/test.sh): the look test's play scene replayed from
# an input script with no window, its end state read with --print. The wizard must have burned the
# thicket and climbed the steps onto the ledge (y about 1.77: the ledge's top, 1.2 m, plus half the
# wizard's height).
#
# Needs the look test's PC build (examples/looktest: build pc); skipped without one. A change to the
# look test's scene, tuning or collision can move the wizard: rerecord the script then
# (build\pc\looktest.exe --record FILE) or retune it with --print.
set -e

cd "$(dirname "$0")/../examples/looktest"
EXE=build/pc/looktest.exe
[ -x "$EXE" ] || EXE=build/pc/looktest
if [ ! -x "$EXE" ]; then
    echo "replay test skipped: no PC build of examples/looktest (build pc there)"
    exit 0
fi

set +e
OUT=$("./$EXE" --input replays/walk_up_the_steps.txt --print Wizard:position --print Thicket/Body:position 2>&1)
CODE=$?
set -e
if [ "$CODE" -ne 0 ] && echo "$OUT" | grep -q "unknown argument '--input'"; then
    echo "replay test FAILED: examples/looktest's PC build is older than replays (build pc there again)"
    exit 1
fi
if [ "$CODE" -ne 0 ]; then
    echo "$OUT"
    echo "replay test FAILED: the PC host exited with code $CODE (2: a panic)"
    exit 1
fi

# "Wizard:position = [x, y, z]" -> y
Y=$(echo "$OUT" | sed -n 's/^Wizard:position = \[[^,]*, *\([^,]*\),.*/\1/p')
if ! echo "$OUT" | grep -q "^Thicket/Body:position: no node"; then
    echo "$OUT"
    echo "replay test FAILED: the thicket didn't burn (its body is still there)"
    exit 1
fi
if [ -z "$Y" ] || ! awk -v y="$Y" 'BEGIN { exit !(y > 1.7 && y < 1.85) }'; then
    echo "$OUT"
    echo "replay test FAILED: the wizard isn't on the ledge (y = ${Y:-?}, wanted about 1.77)"
    exit 1
fi
echo "replay test passed: the wizard climbed onto the ledge (y = $Y)"
