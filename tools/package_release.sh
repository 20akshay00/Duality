#!/usr/bin/env bash
# Packs a release as dist/duality-NAME.zip: the repository's committed files plus the release editor
# (with its DLLs on Windows) and dlsend, both stripped, and, on Linux, the built SDL3. The editor
# finds the engine two folders above itself (build/editor/), so the zip keeps the repository's
# layout: unzip it anywhere and start build/editor/duality-editor.
#
# Usage, from any folder after building the editor (make -f editor.mk PROFILE=release) and dlsend:
#   bash tools/package_release.sh NAME
set -e
cd "$(dirname "$0")/.."
[ -n "$1" ] || { echo "usage: tools/package_release.sh NAME" >&2; exit 1; }
name="duality-$1"
rm -rf "dist/$name" "dist/$name.zip"
mkdir -p "dist/$name/build/editor" "dist/$name/build/tools"
git archive HEAD | tar -x -C "dist/$name"
# The people who unzip it make games: a coding agent gets short notes that say how to start one, in place of
# the long ones for changing the engine.
cp tools/new_game/release_agents.md "dist/$name/AGENTS.md"

shopt -s nullglob
# (Checked by the .exe name first: on Windows "duality-editor" also finds duality-editor.exe.)
# The release profile's editor (editor.mk: -O2, no UBSan), in the zip's build/editor/.
exe=""
[ -f build/editor-release/duality-editor.exe ] && exe=".exe"
[ -f "build/editor-release/duality-editor$exe" ] \
    || { echo "build the release editor first (make -f editor.mk PROFILE=release)" >&2; exit 1; }
cp "build/editor-release/duality-editor$exe" build/editor-release/*.dll "dist/$name/build/editor/"
if [ -f "build/tools/dlsend$exe" ]; then
    cp "build/tools/dlsend$exe" "dist/$name/build/tools/"
fi
# The unstripped editor turns a user's crash report into source lines (tools/crash_lines.sh,
# docs/crash-reports-plan.md R3), so each release keeps it: dist/symbols/duality-NAME-symbols.zip,
# attached to the release beside the users' zips, not inside them. On macOS the debug info stays in
# the object files, which the zip can't carry: dsymutil gathers it into a .dSYM first.
rm -rf "dist/$name-symbols" "dist/symbols/$name-symbols.zip"
mkdir -p "dist/$name-symbols" dist/symbols
cp "build/editor-release/duality-editor$exe" "dist/$name-symbols/"
if [ "$(uname)" = Darwin ]; then
    dsymutil build/editor-release/duality-editor -o "dist/$name-symbols/duality-editor.dSYM"
fi
(cd dist && zip -qr "symbols/$name-symbols.zip" "$name-symbols")
# Debug info only serves a debugger (over nine tenths of the editor's file): the copies lose it.
# -S is understood by GNU's strip and Apple's.
strip -S "dist/$name/build/editor/duality-editor$exe"
[ ! -f "dist/$name/build/tools/dlsend$exe" ] || strip -S "dist/$name/build/tools/dlsend$exe"
# Linux: SDL3 as built from third_party/sdl3 (third_party/sdl3/sdl3.mk), so a PC host links it without
# CMake or the X11 headers. Copied after git archive, so it is newer than its sources and isn't rebuilt.
if [ -f build/sdl3/libSDL3.a ]; then
    mkdir -p "dist/$name/build/sdl3"
    cp build/sdl3/libSDL3.a "dist/$name/build/sdl3/"
fi

(cd dist && zip -qr "$name.zip" "$name")
echo "dist/$name.zip"
echo "dist/symbols/$name-symbols.zip"
