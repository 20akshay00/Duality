#!/usr/bin/env bash
# Run-time unit tests, compiled and run on the PC (no emulator).
#
# Builds build/tests/host_tests.exe incrementally (tools/test.mk: only changed
# files recompile, in parallel), then runs it.
#
# Usage: tools/test.cmd (Windows) or bash tools/test.sh
#   HOST_CXX overrides the compiler (default: GCC 14 in C:\MinGW64; it must support C++20).
set -e

cd "$(dirname "$0")/.."

HOST_CXX="${HOST_CXX:-C:/MinGW64/bin/g++.exe}"
# MSYS2's make (an old MinGW make may come first on PATH).
MAKE="make"
[ -x /c/msys64/usr/bin/make.exe ] && MAKE=/c/msys64/usr/bin/make.exe

"$MAKE" -f tools/test.mk -j"$(nproc)" HOST_CXX="$HOST_CXX"
./build/tests/host_tests.exe
