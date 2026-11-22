@echo off
rem Build with the native Windows BlocksDS install (MSYS2 + Wonderful toolchain).
rem Usage: build            -> make
rem        build clean      -> make clean
rem Any arguments are passed straight to make.

setlocal
set MSYSTEM=UCRT64
set CHERE_INVOKING=1
set BLOCKSDS=/opt/wonderful/thirdparty/blocksds/core
set BLOCKSDSEXT=/opt/wonderful/thirdparty/blocksds/external
set WONDERFUL_TOOLCHAIN=/opt/wonderful

cd /d "%~dp0"
C:\msys64\usr\bin\bash.exe -lc "export PATH=/opt/wonderful/bin:$PATH; make %*"
