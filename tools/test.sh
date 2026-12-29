#!/usr/bin/env bash
# Run-time unit tests, compiled and run on the PC (no emulator).
#
# Builds build/tests/host_tests.exe incrementally (tools/test.mk: only changed
# files recompile, in parallel), then runs it.
#
# Usage: tools/test.cmd (Windows) or bash tools/test.sh
#   HOST_CXX overrides the compiler (default: g++ from the environment; C++20 needed).
#   On Windows, tools/test.cmd runs this in MSYS2's UCRT64 environment (GCC 16).
set -e

cd "$(dirname "$0")/.."

HOST_CXX="${HOST_CXX:-g++}"
# MSYS2's make (an old MinGW make may come first on PATH).
MAKE="make"
[ -x /c/msys64/usr/bin/make.exe ] && MAKE=/c/msys64/usr/bin/make.exe

# Includes follow the layers; folders past the size limit are listed (AGENTS.md "Keeping it navigable").
python3 tools/check_layers.py
python3 tools/check_notes.py
python3 tools/check_spacing.py
# Every compile in duality.mk writes through temporary files (COMPILE_FLAGS_TO_TEMP, FINISH_OBJECT), so a
# build stopped hard can't leave an object that never rebuilds.
if grep -nE -- '-c -o \$@ ' duality.mk; then
    echo "duality.mk: the compiles above write their object directly; use \$(COMPILE_FLAGS_TO_TEMP) and \$(FINISH_OBJECT)"
    exit 1
fi

"$MAKE" -f tools/test.mk -j"$(getconf _NPROCESSORS_ONLN)" HOST_CXX="$HOST_CXX"
./build/tests/host_tests.exe
# A replay of examples/hilltop in the PC host, end to end (needs its PC build).
bash tools/replay_test.sh
python3 tools/plain_reference.py --test
# The docs reader's tests (tests/dldoc), where libclang is installed (tools/test.mk).
if [ -f ./build/tests/dldoc_tests.exe ]; then
    ./build/tests/dldoc_tests.exe
else
    echo "dldoc tests skipped: no libclang (MSYS2: pacman -S mingw-w64-ucrt-x86_64-clang)"
fi
