#!/usr/bin/env bash
# Puts inklecate, ink's compiler (docs/dialogue-plan.md), into duality's toolchain/inklecate, where
# duality.mk and the editor's Story panel look for it: the release pinned below, checked by SHA-256,
# with ink's licence. The full zips' scripts run it (unix.sh, windows.sh), and so does CI, to build
# the examples' dialogue. When toolchain/toolchain.lock exists, the archive gets a line in it.
#
#   bash tools/toolchain/inklecate.sh linux|mac|windows
#
# inklecate is a .NET program, x86-64 only (Apple Silicon runs it through Rosetta). Its callers set
# DOTNET_SYSTEM_GLOBALIZATION_INVARIANT=1, so it runs without the ICU library; the output is the same.
set -euo pipefail
cd "$(dirname "$0")/../.."
source tools/toolchain/common.sh

version=v1.1.1
case "${1:-}" in
    linux)   hash=26f4e188e02536d6e99e73e71d9b13e2c2144187f1368a87e82fd5066176cff8 ;;
    mac)     hash=c516402bca5fa249a7712e62591b048b137eba3098c53f9fb85a4253f9b9e2c0 ;;
    windows) hash=6f317cb4c59bf1b31c6dd61e80c6a2287a1d8c241a703f0586f736ae00871aab ;;
    *) echo "usage: tools/toolchain/inklecate.sh linux|mac|windows" >&2; exit 1 ;;
esac
licence_hash=b7d9f13be2040188af8fa5054b50ad773633e5f0902207c38317fab5268939c2
archive="inklecate_$1.zip"
out=toolchain/inklecate

# check FILE SHA256: stops unless the file is the one pinned here.
check() {
    [ "$(sha256 "$1")" = "$2" ] || { echo "$1 isn't the file pinned in inklecate.sh" >&2; exit 1; }
}

# The archive, unpacked. Windows' private MSYS2 has no unzip, but Windows' own tar reads zip files.
mkdir -p "$out"
curl -fsSL -o "$out/$archive" "https://github.com/inkle/ink/releases/download/$version/$archive"
check "$out/$archive" "$hash"
if command -v unzip > /dev/null; then
    unzip -q -o "$out/$archive" -d "$out"
else
    "$(cygpath "$SYSTEMROOT")/System32/tar.exe" -xf "$out/$archive" -C "$out"
fi
rm "$out/$archive"
chmod +x "$out/inklecate"*

# ink's licence (MIT), which the release archive leaves out
curl -fsSL -o "$out/LICENSE.txt" "https://raw.githubusercontent.com/inkle/ink/$version/LICENSE.txt"
check "$out/LICENSE.txt" "$licence_hash"

if [ -f toolchain/toolchain.lock ]; then
    echo "archive $archive $hash" >> toolchain/toolchain.lock
fi
echo "inklecate $version: $out"
