@echo off
rem Build the DS project in the current directory with the native Windows
rem BlocksDS install (MSYS2 + Wonderful toolchain in C:\msys64).
rem Arguments are passed to make:  build  /  build clean  /  build VERBOSE=1
rem Projects call this through their own build.cmd.

setlocal
set MSYSTEM=UCRT64
set CHERE_INVOKING=1
set BLOCKSDS=/opt/wonderful/thirdparty/blocksds/core
set BLOCKSDSEXT=/opt/wonderful/thirdparty/blocksds/external
set WONDERFUL_TOOLCHAIN=/opt/wonderful

C:\msys64\usr\bin\bash.exe -lc "export PATH=/opt/wonderful/bin:$PATH; make -j%NUMBER_OF_PROCESSORS% -Otarget %*"
