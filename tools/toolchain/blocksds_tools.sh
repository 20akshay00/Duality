#!/usr/bin/env bash
# Builds BlocksDS's GPL tools (ndstool, grit, dlditool) from the sdk's tag, so the full zips carry
# programs whose exact source is in the sources release file (docs/toolchain-plan.md, D4). BlocksDS's
# own builds say v2.0.1-dirty: they were made from changes the tag lacks.
#
#   bash tools/toolchain/blocksds_tools.sh fetch TAG SDK_FOLDER
#   bash tools/toolchain/blocksds_tools.sh build TAG SDK_FOLDER OUT_FOLDER
#   bash tools/toolchain/blocksds_tools.sh repack TAG OUT_FOLDER TOOLCHAIN_FOLDER
#
# Two steps because Windows's private MSYS2 has a compiler but no git: fetch runs in any bash with git.
# build writes OUT_FOLDER/{ndstool,grit,dlditool}/NAME[.exe], the layout of thirdparty/blocksds/core/tools.
# Windows (MSYS2's UCRT64 GCC) and Linux link statically: no DLLs beside them, and Linux's run on
# older distributions than the build machine's. macOS has no static libc.
# repack (Linux and macOS, whose full zips carry package files, not an installed tree) puts them into
# TOOLCHAIN_FOLDER/packages' blocksds-toolchain and rewrites its hash in toolchain.lock.
set -euo pipefail
usage() {
    echo "usage: blocksds_tools.sh fetch TAG SDK_FOLDER | build TAG SDK_FOLDER OUT_FOLDER" >&2
    echo "       blocksds_tools.sh repack TAG OUT_FOLDER TOOLCHAIN_FOLDER" >&2
    exit 1
}
[ $# -ge 3 ] || usage
step=$1 tag=$2 src=$3
if [ "$step" = fetch ]; then
    rm -rf "$src"
    git clone -q --depth 1 -b "$tag" https://codeberg.org/blocksds/sdk "$src"
    git -C "$src" submodule -q update --init --depth 1 tools/ndstool tools/grit
    exit
fi
if [ "$step" = repack ] && [ $# = 4 ]; then
    tc=$4
    source "$(dirname "$0")/common.sh"
    pkg=$(ls "$tc"/packages/blocksds-toolchain-*.pkg.tar.* | grep -v '\.sig$')
    in=thirdparty/blocksds/core/tools
    python3 "$(dirname "$0")/repack_package.py" "$pkg" "$src" \
        "$in/ndstool/ndstool" "$in/grit/grit" "$in/dlditool/dlditool"
    hash=$(sha256 "$pkg")
    awk -v h="$hash" '$1 == "package" && $3 == "blocksds-toolchain" { $5 = h } { print }' \
        "$tc/toolchain.lock" > "$tc/toolchain.lock.new"
    mv "$tc/toolchain.lock.new" "$tc/toolchain.lock"
    echo "# ndstool, grit, dlditool: rebuilt from blocksds/sdk $tag" >> "$tc/toolchain.lock"
    grep blocksds-toolchain "$tc/toolchain.lock"
    exit
fi
[ "$step" = build ] && [ $# = 4 ] || usage
out=$(mkdir -p "$4" && cd "$4" && pwd)
static=-static; [ "$(uname -s)" = Darwin ] && static=
for tool in ndstool grit dlditool; do
    # ndstool's Makefile links iconv only on macOS; Windows has it as a separate library too.
    libs=()
    case "$tool-$(uname -s)" in ndstool-MINGW*|ndstool-MSYS*) libs=(LIBS=-liconv) ;; esac
    # The tag is the version they print; git describe would find no tag in a submodule's shallow clone.
    make -C "$src/tools/$tool" -j"$(getconf _NPROCESSORS_ONLN)" VERSION_STRING="$tag" \
        HOSTCC="gcc $static" HOSTCXX="g++ $static" ${libs[@]+"${libs[@]}"} > /dev/null
    mkdir -p "$out/$tool"
    exe=$tool; [ -e "$src/tools/$tool/$tool.exe" ] && exe=$tool.exe
    install -s -m 755 "$src/tools/$tool/$exe" "$out/$tool/$exe"
    { "$out/$tool/$exe" 2>&1 || true; } | grep -m1 -F "$tag" > /dev/null \
        || { echo "$tool doesn't print $tag" >&2; exit 1; }
done
ls -l "$out"/*/
