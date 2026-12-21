#!/usr/bin/env bash
# Gathers the Linux or macOS full zip's toolchain into duality's toolchain/ (docs/toolchain-plan.md,
# D2): Wonderful's bootstrap archive and every package file the install adds to it, in
# toolchain/packages, and toolchain/toolchain.lock. Installed binaries hold absolute paths, so the zip
# carries these files and the first build installs them (piece 4).
#
# Installs once into a scratch folder to learn which files those are; downloads about 160 MB.
# The release workflow runs it: bash tools/toolchain/unix.sh SCRATCH_FOLDER
set -euo pipefail
cd "$(dirname "$0")/../.."
here=$(pwd)
source tools/toolchain/common.sh
[ -n "${1:-}" ] || { echo "usage: tools/toolchain/unix.sh SCRATCH_FOLDER" >&2; exit 1; }
[ ! -e toolchain/packages ] || { echo "toolchain/packages exists: delete it first" >&2; exit 1; }

case "$(uname -s)-$(uname -m)" in
    Linux-x86_64)  platform=linux;  bootstrap=wf-bootstrap-x86_64.tar.gz ;;
    Linux-aarch64) platform=linux;  bootstrap=wf-bootstrap-aarch64.tar.gz ;;
    Darwin-arm64)  platform=darwin; bootstrap=wf-bootstrap-darwin-aarch64.tar.gz ;;
    *) echo "Wonderful has no toolchain for $(uname -s) $(uname -m)" >&2; exit 1 ;;
esac

w="$1/wonderful"
rm -rf "$w"
mkdir -p "$w" toolchain/packages
curl -fsSL -o "toolchain/packages/$bootstrap" "https://wonderful.asie.pl/bootstrap/$bootstrap"
tar xzf "toolchain/packages/$bootstrap" -C "$w"
export PATH="$w/bin:$PATH"
# The first run upgrades wf-pacman alone and asks to be run again.
wf-pacman -Syu --noconfirm wf-tools || true
wf-pacman -Syu --noconfirm wf-tools
# wf-config names /opt/wonderful in its first line, so BlocksDS's repository is written directly.
printf '[blocksds]\nServer = https://blocksds.skylyrac.net/packages/rolling/%s/$arch/\n' "$platform" \
    > "$w/etc/pacman.d/10-blocksds.conf"
wf-pacman -Syu --noconfirm
wf-pacman -S --noconfirm blocksds-toolchain

# The cache holds exactly the files downloaded on top of the bootstrap.
cp "$w"/pacman/cache/*.pkg.tar.* toolchain/packages/
rm -f toolchain/packages/*.sig
{
    lock_header "$w"
    echo "archive $bootstrap $(sha256 "toolchain/packages/$bootstrap")"
    wf-pacman -Q | lock_packages wonderful toolchain/packages
} > toolchain/toolchain.lock
{ sources_header; sources_wonderful "$platform" "$w"; } > toolchain/SOURCES.txt
# ink's compiler, for games with dialogue (it adds its line to the lock)
bash tools/toolchain/inklecate.sh "$([ "$platform" = darwin ] && echo mac || echo linux)"
echo "toolchain: $(du -sm toolchain | cut -f1) MB"
