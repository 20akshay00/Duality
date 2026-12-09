#!/usr/bin/env bash
# Packs the source code of every GPL or LGPL program in the full zips (docs/toolchain-plan.md, D4)
# into two files: PREFIX-sources-msys2.tar (the Windows zip's MSYS2) and PREFIX-sources-wonderful.tar
# (Wonderful's and BlocksDS's packages, all systems). Reads the SOURCES.txt each full zip holds.
#
#   bash tools/toolchain/sources.sh [--list] OUT_FOLDER PREFIX SOURCES.txt...
#
# --list finds each package's recipe and prints what would be fetched, without fetching it.
#
# Wonderful publishes no source archives. Its recipes (PKGBUILDs) are in the wonderful-packages
# repository and BlocksDS's in blocksds/packages; each system's package is built at its own time, so
# for each package and system the recipe commit whose version matches is looked up in their history.
# Both repositories go in whole (git bundles), with each matched recipe's sources fetched beside them.
set -euo pipefail
list=no
[ "${1:-}" = --list ] && { list=yes; shift; }
[ $# -ge 3 ] || { echo "usage: sources.sh [--list] OUT_FOLDER PREFIX SOURCES.txt..." >&2; exit 1; }
out=$(mkdir -p "$1" && cd "$1" && pwd); prefix=$2; shift 2
work="$out/work"
rm -rf "$work"; mkdir -p "$work/msys2" "$work/wonderful/upstream"
lines=$(cat "$@" | grep -v '^#' | sort -u)

# retry COMMAND...: Codeberg sometimes answers 503 for a while, so each git download gets four tries, over three minutes.
# A failed clone's folder (its last argument) is removed before the next.
retry() {
    local i
    for i in 1 2 3 4; do
        "$@" && return
        [ "$2" = clone ] && rm -rf "${@: -1}"
        [ $i = 4 ] || { echo "retrying in $((30 * i)) s: $*" >&2; sleep $((30 * i)); }
    done
    return 1
}

# --- MSYS2: one signed archive per package base.
while read -r repo base version; do
    file="$base-$version.src.tar.zst"
    url="https://repo.msys2.org/$repo/sources/$file"
    if [ $list = yes ]; then echo "msys2 $url"; continue; fi
    curl -fsSL -o "$work/msys2/$file" "$url"
    curl -fsSL -o "$work/msys2/$file.sig" "$url.sig"
done < <(echo "$lines" | awk '$1 == "msys2" { print $2, $3, $4 }')

# --- The recipe repositories, with their whole history.
retry git clone -q https://codeberg.org/WonderfulToolchain/wonderful-packages.git "$work/wp"
retry git clone -q https://codeberg.org/blocksds/packages.git "$work/bp"

# recipe_version FOLDER SYSTEM: the version a PKGBUILD in FOLDER builds, as pacman prints it.
# Sourcing a recipe only sets variables; its build functions don't run.
recipe_version() (
    set +eu
    cd "$1"
    export WF_PKG_BASE="$2" WF_HOST_OS="$3" CARCH=x86_64
    source ./PKGBUILD > /dev/null 2>&1 || true
    echo "${epoch:+$epoch:}$pkgver-$pkgrel"
)

# recipe_sources FOLDER ...: the recipe's source entries, one per line, each with its SHA-256 (SKIP
# when the recipe checks none).
recipe_sources() (
    set +eu
    cd "$1"
    export WF_PKG_BASE="$2" WF_HOST_OS="$3" CARCH=x86_64
    source ./PKGBUILD > /dev/null 2>&1 || true
    local i
    for i in "${!source[@]}"; do echo "${source[$i]} ${sha256sums[$i]:-SKIP}"; done
)

# match REPO_DIR RECIPE_DIR SYSTEM VERSION: checks out, into $work/recipe, the newest commit whose
# recipe builds VERSION and prints that commit. Fails when none does.
match() {
    local repo=$1 dir=$2 sys=$3 want=${4//\~/:} c
    for c in $(git -C "$repo" log --format=%H -- "$dir" packages/templates config); do
        rm -rf "$work/recipe"; mkdir "$work/recipe"
        git -C "$repo" archive "$c" | tar x -C "$work/recipe"
        [ -f "$work/recipe/$dir/PKGBUILD" ] || continue
        if [ "$(recipe_version "$work/recipe/$dir" "$work/recipe" "$sys")" = "$want" ]; then
            echo "$c"; return
        fi
    done
    echo "no recipe in $repo/$dir builds $want for $sys" >&2; return 1
}

# recipe_folder NAME SYSTEM: where wonderful-packages keeps NAME's recipe today.
recipe_folder() {
    local p=packages/$1
    if [ -f "$work/wp/$p/$2/PKGBUILD" ]; then echo "$p/$2"; return; fi
    if [ -f "$work/wp/$p/PKGBUILD" ]; then echo "$p"; return; fi
    # A package built by another's recipe (gcc-libs by gcc's).
    grep -l "^package_$1()" "$work"/wp/packages/*/PKGBUILD | head -1 | sed "s|^$work/wp/||; s|/PKGBUILD$||"
}

# download URL FILE, with a second place for sites that fail: GitHub's runners can't reach gmplib.org,
# and zlib.net keeps only the latest release (older ones lose their signature).
download() {
    local mirror="" f=${1##*/} v
    case "$1" in
        *//gmplib.org/*) mirror="https://ftpmirror.gnu.org/gnu/gmp/$f" ;;
        *//zlib.net/*) v=${f#zlib-}; v=${v%%.tar*}
            mirror="https://github.com/madler/zlib/releases/download/v$v/$f" ;;
    esac
    curl -fsSL --retry 3 --connect-timeout 30 -o "$2" "$1" ||
        { [ -n "$mirror" ] && curl -fsSL --retry 3 --connect-timeout 30 -o "$2" "$mirror"; } ||
        { echo "can't download $1" >&2; return 1; }
}

# fetch ENTRY SHA256 VERSION: one source entry (NAME::URL or URL) into upstream/. A git entry is packed at the
# commit the version names (".r123.abcdef0"), else at its #commit, #tag or #branch.
fetch() {
    local entry=$1 sum=$2 version=$3 url ref name commit
    url=${entry#*::}
    case "$url" in
    git+*)
        url=${url#git+}; ref=${url#*#}; [ "$ref" = "$url" ] && ref=""; url=${url%%#*}; ref=${ref%%\?*}
        name=$(basename "$url" .git)
        commit=$(echo "$version" | sed -nE 's/.*\.r[0-9]+\.([0-9a-f]{7,})-[0-9]+$/\1/p')
        at=${commit:-${ref#*=}}; at=${at:-HEAD}
        [ $list = yes ] && { echo "  git $url at $at"; return; }
        file="$work/wonderful/upstream/$name-$at.tar.xz"
        [ -e "$file" ] && return
        # A bare name, as makepkg uses it: wf-pacman's recipe asks for the tag "wonderful", which is a branch.
        want=$at
        if [ -n "$commit" ]; then
            # Servers fetch a commit by its full hash only; a clone of the commits alone (no files,
            # 94 MB and two minutes for GCC) expands the short one.
            local branch=()
            [ "${ref%%=*}" = branch ] && branch=(--single-branch -b "${ref#branch=}")
            rm -rf "$work/commits"
            retry git clone -q --bare --filter=tree:0 "${branch[@]}" "$url" "$work/commits"
            want=$(git -C "$work/commits" rev-parse "$commit^{commit}")
        fi
        rm -rf "$work/clone"; git init -q "$work/clone"
        retry git -C "$work/clone" fetch -q --depth 1 "$url" "$want"
        git -C "$work/clone" checkout -q FETCH_HEAD
        tar cf - -C "$work" --exclude=.git --transform "s|^clone|$name-$at|" clone | xz -T0 > "$file"
        ;;
    http://*|https://*|ftp://*)
        name=${url##*/}
        [ $list = yes ] && { echo "  url $url"; return; }
        [ -e "$work/wonderful/upstream/$name" ] && return
        download "$url" "$work/wonderful/upstream/$name"
        # The recipe's checksum proves a mirror's file is the one the package was built from.
        if [ "$sum" != SKIP ] &&
            [ "$(sha256sum "$work/wonderful/upstream/$name" | cut -d' ' -f1)" != "$sum" ]; then
            echo "$url: SHA-256 differs from the recipe's" >&2; return 1
        fi
        ;;
    *) ;; # A file of the recipe's own folder: in the bundle.
    esac
}

manifest="$work/wonderful/MANIFEST.txt"
echo "# SYSTEM PACKAGE VERSION RECIPE_REPOSITORY RECIPE_FOLDER COMMIT" > "$manifest"
while read -r sys name version; do
    dir=$(recipe_folder "$name" "$sys")
    [ -n "$dir" ] || { echo "no recipe for $name" >&2; exit 1; }
    commit=$(match "$work/wp" "$dir" "$sys" "$version")
    echo "$sys $name $version wonderful-packages $dir $commit" | tee -a "$manifest"
    recipe_sources "$work/recipe/$dir" "$work/recipe" "$sys" | while read -r e sum; do fetch "$e" "$sum" "$version"; done
done < <(echo "$lines" | awk '$1 == "wonderful" { print $2, $3, $4 }')

# BlocksDS: the recipe clones the SDK at its tag with submodules (the GPL tools are submodules) and,
# on Windows only, adds -liconv to ndstool's Makefile, which is why that build reads "-dirty".
for tag in $(echo "$lines" | awk '$1 == "blocksds" { print $3 }' | sort -u); do
    v=${tag#v}
    commit=$(git -C "$work/bp" log --format=%H -S"pkgver=$v" -- blocksds-toolchain/PKGBUILD | tail -1)
    [ -n "$commit" ] || { echo "no blocksds-toolchain recipe for $v" >&2; exit 1; }
    echo "all blocksds-toolchain $v blocksds-packages blocksds-toolchain $commit" | tee -a "$manifest"
    [ $list = yes ] && { echo "  git https://codeberg.org/blocksds/sdk at $tag, with submodules"; continue; }
    rm -rf "$work/sdk"
    retry git clone -q --depth 1 --recurse-submodules --shallow-submodules -b "$tag" \
        https://codeberg.org/blocksds/sdk "$work/sdk"
    (cd "$work" && tar cf - --exclude=.git "sdk") | xz -T0 > "$work/wonderful/upstream/blocksds-sdk-$tag.tar.xz"
done
[ $list = yes ] && exit 0

git -C "$work/wp" bundle create -q "$work/wonderful/wonderful-packages.bundle" --all
git -C "$work/bp" bundle create -q "$work/wonderful/blocksds-packages.bundle" --all
cat > "$work/wonderful/README.txt" <<'EOF'
The source code of the GPL and LGPL programs from Wonderful and BlocksDS in duality's full zips.
MANIFEST.txt names each package, its version and the recipe commit that builds it. The recipes are
in wonderful-packages.bundle and blocksds-packages.bundle (git clone FILE.bundle, then git checkout
COMMIT); upstream/ holds the source each recipe downloads.
EOF
cat > "$work/msys2/README.txt" <<'EOF'
The source code of the GPL and LGPL programs from MSYS2 in duality's Windows full zip, as MSYS2
publishes it: one archive per package base, with MSYS2's signature.
EOF
cp "$@" "$work/wonderful/"
(cd "$work" && tar cf "$out/$prefix-sources-msys2.tar" msys2)
(cd "$work" && tar cf "$out/$prefix-sources-wonderful.tar" wonderful)
ls -l "$out"/*.tar
