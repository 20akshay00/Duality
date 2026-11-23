#!/usr/bin/env bash
# Run-time unit tests, compiled and run on the PC (no emulator).
#
# Compiles every engine source EXCEPT duality/platform/nds/, plus tests/,
# with an ordinary PC compiler. This doubles as a tripwire: if any engine
# file outside platform/ starts depending on DS-only headers, this build
# breaks.
#
# Usage: tools/test.cmd (Windows) or bash tools/test.sh
#   HOST_CXX overrides the compiler (default: GCC 14 in C:\MinGW64; it must support C++20).
set -e

cd "$(dirname "$0")/.."

HOST_CXX="${HOST_CXX:-/c/MinGW64/bin/g++}"
OUT=build/tests/host_tests.exe
mkdir -p build/tests

SOURCES="$(find duality -name '*.cpp' -not -path 'duality/platform/nds/*') $(find tests -name '*.cpp')"

# -static: the test program carries its own C++ runtime, so it runs without
# the compiler's DLLs on PATH.
"$HOST_CXX" -std=c++20 -O1 -g -Wall -Wextra -static -I. $SOURCES -o "$OUT"

"./$OUT"
