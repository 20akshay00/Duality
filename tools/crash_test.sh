#!/usr/bin/env bash
# The editor's crash handler, end to end (docs/crash-reports-plan.md, R2):
#
#   tools/crash_test.sh [EDITOR [SYMBOLS]]     (default: build/editor/duality-editor, .exe on Windows)
#
# Runs the editor with --crash-test, which writes through a null pointer before any window opens,
# and checks the report it leaves in build/crash-reports/ beside the editor's folder: it names the
# crash, has at least one return address and quotes the log. With SYMBOLS, the unstripped editor of
# the same build (R3), tools/crash_lines.sh must find crashTestNullWrite among the report's frames.
# The report is deleted afterwards, so
# the next real start doesn't offer it. The run moves the editor's old logs along like any start.
set -e

cd "$(dirname "$0")/.."
EXE=${1:-build/editor/duality-editor}
[ -x "$EXE" ] || EXE="$EXE.exe"
SYMBOLS=$2
if [ ! -x "$EXE" ]; then
    echo "crash test FAILED: no editor at ${1:-build/editor/duality-editor} (tools/editor.cmd build)"
    exit 1
fi
REPORTS="$(dirname "$EXE")/../crash-reports"

before=$(ls "$REPORTS" 2> /dev/null || true)
set +e
"$EXE" --crash-test > /dev/null 2>&1
CODE=$?
set -e
if [ "$CODE" -eq 0 ]; then
    echo "crash test FAILED: the editor exited normally (older than --crash-test?)"
    exit 1
fi

REPORT=""
for name in $(ls "$REPORTS" 2> /dev/null); do
    case "$name" in editor-*.txt) ;; *) continue ;; esac
    echo "$before" | grep -qxF "$name" || REPORT="$REPORTS/$name"
done
if [ -z "$REPORT" ]; then
    echo "crash test FAILED: the editor crashed (exit $CODE) but left no report in $REPORTS"
    exit 1
fi

fail() {
    cat "$REPORT"
    echo "crash test FAILED: $1"
    exit 1
}
grep -qE '^crash: (SIGSEGV|EXCEPTION_ACCESS_VIOLATION)' "$REPORT" || fail "the report doesn't name SIGSEGV or an access violation"
grep -qE '^load address: 0x[0-9a-f]{16}$' "$REPORT" || fail "the report has no load address"
sed -n '/^frames:$/,/^log/p' "$REPORT" | grep -qE '^0x[0-9a-f]{16}$' || fail "the report has no return addresses"
grep -q '^log (its last lines):$' "$REPORT" || fail "the report doesn't quote the log"
grep -q 'duality editor' "$REPORT" || fail "the quoted log lacks its first line"
if [ -n "$SYMBOLS" ]; then
    lines=$(bash tools/crash_lines.sh "$REPORT" "$SYMBOLS") || fail "tools/crash_lines.sh failed"
    echo "$lines" | grep -q 'crashTestNullWrite' \
        || { echo "$lines"; fail "the report read with $SYMBOLS doesn't name crashTestNullWrite"; }
    echo "$lines" | head -n 4
fi

rm "$REPORT"
echo "crash test passed (exit $CODE)"
