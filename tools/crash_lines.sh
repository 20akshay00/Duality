#!/usr/bin/env bash
# Turns a crash report's return addresses into functions and source lines (docs/crash-reports-plan.md, R3):
#
#   tools/crash_lines.sh REPORT EDITOR
#
# EDITOR is the unstripped editor of the build that wrote the report: from the release's
# duality-NAME-symbols zip, or build/editor-release/ for a build of one's own. On macOS it may be the
# program or its .dSYM folder; the debug info is in the .dSYM.
#
# The report's addresses are where the code sat in memory in that run, and the system loads the
# program at a different address each run, so each becomes an address in the file first:
#   Linux    address - load address              (the editor is position-independent: its file starts at 0)
#   Windows  address - load address + ImageBase  (MinGW's addr2line takes the file's own addresses)
#   macOS    atos takes the load address itself
# A return address points just after its call instruction, which can be the next line: 1 is taken off
# every address but the crash's own, so it lands inside the call.
set -e

REPORT=$1
EDITOR=$2
# MSYS2's bash finds "duality-editor" when only duality-editor.exe exists, but objdump doesn't.
[ ! -f "$EDITOR.exe" ] || EDITOR="$EDITOR.exe"
if [ ! -f "$REPORT" ] || [ ! -e "$EDITOR" ]; then
    echo "usage: tools/crash_lines.sh REPORT EDITOR (the unstripped editor of the report's build)" >&2
    exit 1
fi

field() { sed -n "s/^$1: //p" "$REPORT" | head -n 1 | tr -d '\r'; }
system=$(field system)
load=$(field "load address")
crash=$(field "crash address")
version=$(field version)
[ -n "$load" ] || { echo "$REPORT has no load address: not a duality crash report?" >&2; exit 1; }

# The frames: the hex lines after "frames:", up to the first line that isn't one.
frames=$(sed -n '/^frames:/,$p' "$REPORT" | tail -n +2 | tr -d '\r' | sed '/^0x[0-9a-f]*$/!q' | grep '^0x' || true)
[ -n "$frames" ] || { echo "$REPORT lists no frames" >&2; exit 1; }

# A report read with another build's editor gives wrong lines that look right. The version is a
# string in the program, so the right file holds it.
binary=$EDITOR
[ -d "$EDITOR" ] && binary="$EDITOR/Contents/Resources/DWARF/$(basename "$EDITOR" .dSYM)"
if [ -n "$version" ] && [ "$version" != unknown ] && [ ! -d "$EDITOR" ] \
    && ! LC_ALL=C grep -aqF "$version" "$EDITOR"; then
    echo "warning: $EDITOR doesn't contain the report's version ($version); the lines below may be wrong" >&2
fi

# The address to look up for each frame.
lookups=""
for address in $frames; do
    a=$((address))
    [ "$address" = "$crash" ] || a=$((a - 1))
    lookups="$lookups $(printf '0x%x' "$a")"
done

echo "$system crash: $(field crash)"
if [ "$system" = macOS ]; then
    [ -d "$EDITOR" ] || { [ -d "$EDITOR.dSYM" ] && binary="$EDITOR.dSYM/Contents/Resources/DWARF/$(basename "$EDITOR")"; }
    n=0
    # shellcheck disable=SC2086
    atos -o "$binary" -l "$load" $lookups | while IFS= read -r line; do
        echo "#$n $line"
        n=$((n + 1))
    done
    exit 0
fi

base=0
if [ "$system" = Windows ]; then
    base=$(objdump -p "$EDITOR" | sed -n 's/^ImageBase[[:space:]]*//p')
    [ -n "$base" ] || { echo "objdump found no ImageBase in $EDITOR" >&2; exit 1; }
    base=$((0x$base))
fi

# One addr2line run for every frame: -a starts each frame's answer with its address, and -i adds a
# line "(inlined by) ..." for each function the optimiser inlined there.
files=""
for a in $lookups; do
    if [ $((a)) -lt $((load)) ]; then
        files="$files 0x0" # below the editor: a system library's frame
    else
        files="$files $(printf '0x%x' $((a - load + base)))"
    fi
done
# shellcheck disable=SC2086
echo $files | tr ' ' '\n' | addr2line -a -p -f -C -i -e "$EDITOR" | awk '
    /^0x/ { sub(/^0x[0-9a-f]*: /, ""); printf "#%d %s\n", n++, $0; next }
    { print "   " $0 }'
