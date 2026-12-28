#!/usr/bin/env bash
# The PC host's replays, end to end (run by tools/test.sh): the look test's play scene replayed from
# an input script with no window, its end state read with --print. The wizard must have burned the
# thicket and climbed the steps onto the ledge (y about 1.77: the ledge's top, 1.2 m, plus half the
# wizard's height).
#
# Needs a PC build of the look test (examples/looktest: build pc); skipped without one, and brought up to date
# first: an old one would test the engine as it was, and not know the newer arguments. A change to the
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
MAKE="make"
[ -x /c/msys64/usr/bin/make.exe ] && MAKE=/c/msys64/usr/bin/make.exe
if ! BUILD=$("$MAKE" -j"$(getconf _NPROCESSORS_ONLN)" -Otarget pc 2>&1); then
    echo "$BUILD" | tail -n 30
    echo "replay test FAILED: examples/looktest doesn't build (build pc there)"
    exit 1
fi

set +e
OUT=$("./$EXE" --input replays/walk_up_the_steps.txt --print Wizard:position --print Thicket/Body:position 2>&1)
CODE=$?
set -e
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

# The same walk played in steps (--step, duality/pc_tools/step_session.h) and recorded: the steps, the replay
# above and a replay of the recording must all end in the same place, to the last digit.
WANT=$(echo "$OUT" | grep '^Wizard:position')
TEMP_DIR=$(mktemp -d)
trap 'rm -rf "$TEMP_DIR"' EXIT
STEPS=$("./$EXE" --step --record "$TEMP_DIR/steps.txt" --print Wizard:position 2>"$TEMP_DIR/log" <<'END' | tr -d '\r'
{"ask":"step","frames":60,"hold":"Up"}
{"ask":"step","frames":41,"hold":"Left"}
{"ask":"step","frames":12,"hold":"Up"}
{"ask":"step","frames":7}
{"ask":"nodes","type":"MeshInstance3D"}
{"ask":"step","frames":81,"hold":"A"}
{"ask":"step","frames":9}
{"ask":"step","frames":5,"hold":"Right"}
{"ask":"step","frames":18}
{"ask":"step","frames":0}
{"ask":"step","frames":27,"hold":"Up"}
{"ask":"step","frames":16,"hold":"Up Right"}
{"ask":"step","frames":24,"hold":"Up"}
{"ask":"step","frames":16,"hold":"Up Right"}
{"ask":"step","frames":24,"hold":"Up"}
{"ask":"step","frames":11,"hold":"Up Right"}
{"ask":"step","frames":69,"hold":"Up"}
{"ask":"node","path":"Wizard","properties":["position"]}
{"ask":"quit"}
END
)
STEPPED=$(tr -d '\r' < "$TEMP_DIR/log" | grep '^Wizard:position')
REPLAYED=$("./$EXE" --input "$TEMP_DIR/steps.txt" --frames 420 --print Wizard:position 2>&1 | tr -d '\r' | grep '^Wizard:position')
WANT=$(echo "$WANT" | tr -d '\r')
if [ "$STEPPED" != "$WANT" ] || [ "$REPLAYED" != "$WANT" ]; then
    echo "$STEPS"
    echo "step test FAILED: the replay ends at $WANT, the steps at $STEPPED, their recording at $REPLAYED"
    exit 1
fi
# Only answers on stdout, one a request (quit has none), and the bad step refused without stopping the game.
if [ "$(echo "$STEPS" | wc -l)" -ne 18 ] || echo "$STEPS" | grep -qv '^{' ||
    ! echo "$STEPS" | grep -q '^{"error":"\\"frames\\"' || ! echo "$STEPS" | grep -q '"frame":419'; then
    echo "$STEPS"
    echo "step test FAILED: the answers aren't as expected"
    exit 1
fi
echo "step test passed: steps, their recording and the replay agree ($WANT)"
