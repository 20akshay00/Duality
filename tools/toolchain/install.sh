#!/usr/bin/env bash
# The first-run install of a Linux or macOS full zip's toolchain (docs/toolchain-plan.md, D2): installs
# the files in toolchain/packages into toolchain/wonderful, offline, after checking each against
# toolchain.lock, then makes D6's cuts. The editor runs it when toolchain/wonderful doesn't exist yet,
# and for Reinstall toolchain.
#
# wf-pacman writes the folder's absolute path into the Linux binaries. On macOS it leaves
# /opt/wonderful in them, so this script rewrites those paths and signs each changed file again
# (arm64 macOS runs only signed code). Either way a moved duality folder needs this run again.
#
#   bash tools/toolchain/install.sh
set -euo pipefail
cd "$(dirname "$0")/../.."
source tools/toolchain/common.sh
tc="$(pwd)/toolchain"
w="$tc/wonderful"
lock="$tc/toolchain.lock"
[ -f "$lock" ] && [ -d "$tc/packages" ] \
    || { echo "There is no toolchain/packages folder: only a full zip has one." >&2; exit 1; }

# check FILE SHA256: stops if the file isn't the one the release was tested with.
check() {
    [ "$(sha256 "$1")" = "$2" ] \
        || { echo "${1#$tc/} isn't the file in toolchain.lock: unzip the full zip again." >&2; exit 1; }
}
read -r bootstrap bootstrap_hash < <(awk '$1 == "archive" && $2 ~ /^wf-bootstrap/ { print $2, $3 }' "$lock") \
    || { echo "toolchain.lock names no bootstrap archive." >&2; exit 1; }
check "$tc/packages/$bootstrap" "$bootstrap_hash"
# A package whose hash is "-" came inside the bootstrap archive.
files=()
while read -r name version hash; do
    file=$(ls "$tc/packages/$name-$version-"*.pkg.tar.* 2> /dev/null | head -1 || true)
    [ -n "$file" ] || { echo "toolchain/packages lacks $name $version: unzip the full zip again." >&2; exit 1; }
    check "$file" "$hash"
    files+=("$file")
done < <(awk '$1 == "package" && $2 == "wonderful" && $5 != "-" { print $3, $4, $5 }' "$lock")

echo "Installing the toolchain into toolchain/wonderful (${#files[@]} packages)"
rm -rf "$w"
mkdir -p "$w"
tar xzf "$tc/packages/$bootstrap" -C "$w"
# --noscriptlet: the only install script is wf-tools-lua's `wf-config migrate`, which can't run here
# (its first line names /opt/wonderful/bin/wf-lua) and only acts on an install that had BlocksDS's
# old thirdparty-blocksds packages. pacman's hooks, such as Linux's loader rewrite, still run.
"$w/bin/wf-pacman" -U --noconfirm --noscriptlet "${files[@]}" > /dev/null
trim_wonderful "$w"

if [ "$(uname -s)" = Darwin ]; then
    n=0
    while IFS= read -r f; do
        olds=$(otool -L "$f" 2> /dev/null | awk '/\/opt\/wonderful\// { print $1 }' || true)
        [ -n "$olds" ] || continue
        for old in $olds; do
            install_name_tool -change "$old" "$w${old#/opt/wonderful}" "$f" 2>&1 \
                | grep -v "invalidate the code signature" || true
        done
        codesign -f -s - "$f" 2>&1 | grep -v "replacing existing signature" || true
        n=$((n + 1))
    done < <(find "$w" -type f \( -perm -u+x -o -name '*.dylib' \))
    for s in $(grep -l '^#!/opt/wonderful' "$w"/bin/* || true); do
        sed -i '' "1s|^#!/opt/wonderful|#!$w|" "$s"
    done
    echo "macOS: $n files now name toolchain/wonderful instead of /opt/wonderful"
fi

"$w/toolchain/gcc-arm-none-eabi/bin/arm-none-eabi-gcc" --version | head -1
echo "BlocksDS $(cat "$w/thirdparty/blocksds/core/version.txt"); $(du -sm "$w" | cut -f1) MB"
