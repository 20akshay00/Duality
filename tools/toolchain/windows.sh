#!/usr/bin/env bash
# The second half of windows.cmd, run by the private MSYS2's bash from duality's folder: installs the
# packages, writes toolchain/toolchain.lock and deletes what no build uses (docs/toolchain-plan.md).
set -euo pipefail
here=$(pwd)
tc="$here/toolchain"
source "$here/tools/toolchain/common.sh"

# The PC host's compiler and SDL3; pkg-config and cmp are used by its build.
pacman -S --noconfirm --needed make diffutils \
    mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-sdl3 mingw-w64-ucrt-x86_64-pkgconf

# Wonderful at this MSYS2's /opt/wonderful, the only place it supports on Windows.
bootstrap=wf-bootstrap-windows-x86_64.tar.gz
mkdir -p /opt/wonderful
cd /opt/wonderful
curl -fsSLO "https://wonderful.asie.pl/bootstrap/$bootstrap"
tar xzf "$bootstrap"
export PATH=/opt/wonderful/bin:$PATH
# The first run upgrades wf-pacman alone and asks to be run again.
wf-pacman -Syu --noconfirm wf-tools || true
wf-pacman -Syu --noconfirm wf-tools
# wf-config no longer knows the repository's old name "blocks", so its file is written directly.
printf '[blocksds]\nServer = https://blocksds.skylyrac.net/packages/rolling/windows/$arch/\n' \
    > /opt/wonderful/etc/pacman.d/10-blocksds.conf
wf-pacman -Syu --noconfirm
wf-pacman -S --noconfirm blocksds-toolchain
cd "$here"

{
    lock_header /opt/wonderful
    echo "archive msys2-base $(sha256 "$tc/msys2-base.sfx.exe")"
    echo "archive $bootstrap $(sha256 "/opt/wonderful/$bootstrap")"
    pacman -Q | lock_packages msys2 /var/cache/pacman/pkg
    wf-pacman -Q | lock_packages wonderful /opt/wonderful/pacman/cache
} > "$tc/toolchain.lock"
# MSYS2 publishes sources per package base (one source builds several packages), which pacman -Q
# doesn't show, so the installed packages' records are read directly.
{
    sources_header
    for d in /var/lib/pacman/local/*/; do
        awk 'BEGIN { RS = ""; FS = "\n" }
             $1 == "%NAME%" { n = $2 } $1 == "%BASE%" { b = $2 } $1 == "%VERSION%" { v = $2 }
             $1 == "%LICENSE%" { for (i = 2; i <= NF; i++) l = l " " $i }
             END { if (tolower(l) ~ /gpl/)
                       print "msys2", (n ~ /^mingw-w64-/ ? "mingw" : "msys"), (b != "" ? b : n), v }' "$d/desc"
    done | sort -u
    sources_wonderful windows /opt/wonderful
} > "$tc/SOURCES.txt"
rm "$tc/msys2-base.sfx.exe" "/opt/wonderful/$bootstrap"
# ink's compiler, for games with dialogue (it adds its line to the lock)
bash "$here/tools/toolchain/inklecate.sh" windows

# D6's cuts. Licences (share/licenses) stay.
rm -rf /var/cache/pacman/pkg/* /opt/wonderful/pacman/cache/*
for d in /usr/share /ucrt64/share; do rm -rf "$d"/{locale,man,doc,info,gtk-doc}; done
trim_wonderful /opt/wonderful
# The keyring's private key was made on the release machine and would be the same in every copy.
# Without it MSYS2's first start would make a new one and refresh the keys over the network (the
# hygiene rule: nothing is downloaded), so that step goes too; pacman then says the keyring isn't
# set up if someone runs it. Home and temp files are the release machine's.
rm -rf /etc/pacman.d/gnupg /etc/post-install/07-pacman-key.post /home/* /tmp/*
echo "toolchain: $(du -sm "$tc" | cut -f1) MB"
