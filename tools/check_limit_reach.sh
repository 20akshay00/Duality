#!/usr/bin/env bash
# Checks dllimits (tools/dllimits) against the compilers: every engine source whose code an engine limit
# changes must be in its list, or a game with that limit would link files that disagree about a class's size.
#
# Each limit is defined as its own name (-DDL_LABELS=DL_LABELS), so it stays readable in the preprocessor's
# output, and each engine source is preprocessed for the DS, the PC host and dlscene. A limit found there and
# missing from dllimits's list is an error. Files listed without need only cost compile time.
#
# Usage: bash tools/check_limit_reach.sh, in the shell build.cmd uses (MSYS2 UCRT64 on Windows). Takes about a
# minute. Run it after changing dllimits or how the engine's sources use limits, and before a release.
set -e
cd "$(dirname "$0")/.."
HOST_CXX="${HOST_CXX:-g++}"
WONDERFUL_TOOLCHAIN="${WONDERFUL_TOOLCHAIN:-/opt/wonderful}"
if [ -z "$BLOCKSDS" ]; then
    BLOCKSDS=/opt/blocksds/core
    [ -d "$BLOCKSDS" ] || BLOCKSDS="$WONDERFUL_TOOLCHAIN/thirdparty/blocksds/core"
fi
DS_CXX="${ARM_NONE_EABI_PATH:-$WONDERFUL_TOOLCHAIN/toolchain/gcc-arm-none-eabi/bin/}arm-none-eabi-g++"

header=duality/core/memory/engine_limits.h
limits=$(sed -nE 's/^#ifndef (DL_[A-Z0-9_]+).*/\1/p' $header | sort)
names=$(echo $limits | tr ' ' '|')
# In an #if the marker counts as 0 and leaves no trace.
if grep -rnE "^[[:space:]]*#[[:space:]]*(el)?if.*[^A-Z0-9_]($names)([^A-Z0-9_]|\$)" duality tools/dlscene --include=*.h --include=*.cpp \
        | grep -v "^$header:"; then
    echo "check_limit_reach: the lines above test a limit in an #if, which this check can't follow" >&2
    exit 1
fi

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
marks=$(for l in $limits; do printf -- '-D%s=%s ' "$l" "$l"; done)
common="-I. -Ithird_party/inkcpp/inkcpp/include -Ithird_party/inkcpp/shared/public $marks"
pc="-std=c++20 $common -Ithird_party/maxmod/include -Ithird_party/imgui $(pkg-config --cflags sdl3)"
ds="-std=gnu++20 $common -mthumb -mcpu=arm946e-s+nofp -fno-exceptions -fno-rtti -DDL_LINK
    -specs=$BLOCKSDS/sys/crts/ds_arm9.specs -I$BLOCKSDS/libs/maxmod/include -I$BLOCKSDS/libs/libnds/include
    -I$BLOCKSDS/libs/dswifi/include"

# One source: "PATH LIMIT" for each limit in its code (engine_limits.h's own lines left out).
cat > "$work/one.sh" <<'ONE'
set -o pipefail
out="$WORK/$1-$(echo "$2" | tr / _)"
[ "$1" = ds ] && compile="$DS_CXX $DS_FLAGS" || compile="$HOST_CXX $PC_FLAGS"
$compile -E "$2" 2> "$out.err" | awk -v path="$2" -v names="$NAMES" '
    BEGIN { n = split(names, list, "|"); for (i = 1; i <= n; i++) limit[list[i]] = 1 }
    /^# [0-9]+ "/ { skip = index($0, "core/memory/engine_limits.h\"") > 0; next }
    !skip && /DL_/ {
        line = $0
        while (match(line, /[A-Za-z_][A-Za-z0-9_]*/)) {
            name = substr(line, RSTART, RLENGTH); line = substr(line, RSTART + RLENGTH)
            if (name in limit && !(name in seen)) { seen[name] = 1; print path, name }
        }
    }' > "$out.found" || { echo "check_limit_reach: $2 ($1) doesn't preprocess:" >&2; cat "$out.err" >&2; exit 1; }
ONE
export WORK="$work" DS_CXX HOST_CXX NAMES="$names" DS_FLAGS="$(echo $ds)" PC_FLAGS="$(echo $pc)"
jobs=$(getconf _NPROCESSORS_ONLN)
{
    find duality tools/dlscene -name '*.cpp' -not -path '*/platform/nds/*' | sed 's/^/pc /'
    find duality -name '*.cpp' -not -path '*/asset_pipeline/*' -not -path '*/pc_tools/*' -not -path '*/platform/pc/*' | sed 's/^/ds /'
} > "$work/sources"
xargs -P "$jobs" -n 2 bash "$work/one.sh" < "$work/sources"
cat "$work"/*.found | sort -u > "$work/needed"

$HOST_CXX -std=c++20 -O1 -I. -o "$work/dllimits.exe" tools/dllimits/main.cpp duality/asset_pipeline/source_code/limit_reach.cpp
for l in $limits; do
    "$work/dllimits.exe" . "$work/list.mk" "-D$l=1"
    sed -nE 's/^    ([^ ]+\.cpp).*/\1/p' "$work/list.mk" | sed "s/\$/ $l/"
done | sort -u > "$work/listed"

# Every limit is used somewhere: one with no hits means that the check has stopped seeing it.
for l in $limits; do
    grep -q " $l\$" "$work/needed" || { echo "check_limit_reach: no source uses $l" >&2; exit 1; }
done
missed=$(comm -23 "$work/needed" "$work/listed")
if [ -n "$missed" ]; then
    echo "check_limit_reach: limits that change these files, which dllimits doesn't list:" >&2
    echo "$missed" >&2
    exit 1
fi
echo "check_limit_reach: $(wc -l < "$work/sources") compiles, $(echo $limits | wc -w) limits: dllimits lists every file they" \
     "change ($(wc -l < "$work/needed") pairs, and $(comm -13 "$work/needed" "$work/listed" | wc -l) to be safe)"
