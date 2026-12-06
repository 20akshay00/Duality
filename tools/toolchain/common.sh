# Shared by windows.sh and unix.sh (sourced): toolchain.lock's lines and D6's cuts in a Wonderful tree.

# sha256 FILE: the file's SHA-256 (macOS has shasum, not sha256sum).
sha256() {
    if command -v sha256sum > /dev/null; then sha256sum "$1" | cut -d' ' -f1
    else shasum -a 256 "$1" | cut -d' ' -f1; fi
}

lock_header() {
    echo "# The toolchain this release was built and tested with (docs/toolchain-plan.md, D3)."
    echo "# blocksds VERSION; archive NAME SHA256; package SOURCE NAME VERSION SHA256"
    echo "# (SHA-256 of the package file; - when the package came inside an archive above)."
    echo "blocksds $(cat "$1/thirdparty/blocksds/core/version.txt")"
}

# lock_packages SOURCE CACHE_DIR: reads "name version" lines (pacman -Q) and prints one lock line each.
lock_packages() {
    local name version file
    while read -r name version; do
        file=$(ls "$2/$name-$version-"*.pkg.tar.* 2> /dev/null | grep -v '\.sig$' | head -1 || true)
        echo "package $1 $name $version $([ -n "$file" ] && sha256 "$file" || echo -)"
    done
}

# SOURCES.txt (D4): one line per GPL or LGPL program in the toolchain, read by sources.sh in the release
# workflow, which packs each one's source into the release.
sources_header() {
    echo "# The GPL and LGPL programs in this toolchain (docs/toolchain-plan.md, D4). Their source code is in"
    echo "# the files sources-msys2 and sources-wonderful of the release this zip came from."
    echo "# msys2 REPOSITORY BASE VERSION; wonderful SYSTEM NAME VERSION; blocksds SYSTEM TAG"
    echo "# runtime-gcc-libs is left out: it copies the build machine's GCC runtime libraries, which GCC's"
    echo "# runtime library exception lets anyone pass on."
}

# sources_wonderful SYSTEM ROOT: Wonderful's packages by licence. blocksds-toolchain's licence reads
# "complex"; its GPL tools (ndstool, grit, dlditool) are covered by the blocksds line.
sources_wonderful() {
    wf-pacman -Qi | awk -v sys="$1" '
        /^Name /{ n = $3 } /^Version /{ v = $3 }
        /^Licenses / && tolower($0) ~ /gpl/ && n != "runtime-gcc-libs" { print "wonderful", sys, n, v }'
    echo "blocksds $1 $(sed 's/-dirty$//' "$2/thirdparty/blocksds/core/version.txt")"
}

# trim_wonderful ROOT: D6's cuts in an installed Wonderful tree. Licences stay.
trim_wonderful() {
    local gcc="$1/toolchain/gcc-arm-none-eabi"
    find "$1" -type d -path '*/share/*' \( -name locale -o -name man -o -name doc -o -name info \) \
        -prune -exec rm -rf {} +
    rm -rf "$gcc/share"
    # Libraries for CPUs the DS lacks (the ARM11 MPCore and Cortex-M0); the DS builds for ARMv5TE and ARMv4T.
    find "$gcc" -type d \( -name mpcore -o -path '*/thumb/armv6-m' \) -prune -exec rm -rf {} +
    # The Objective-C compiler.
    find "$gcc" -name 'cc1obj*' -delete
}
