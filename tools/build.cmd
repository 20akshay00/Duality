@echo off
rem Build the DS project in the current directory with BlocksDS (MSYS2 + Wonderful).
rem Arguments are passed to make:  build  /  build clean  /  build VERBOSE=1
rem Projects call this through their own build.cmd.
rem
rem The editor names the toolchain it found (editor/project/builds/toolchain_finder.h) in
rem DL_MSYS2, WONDERFUL_TOOLCHAIN and BLOCKSDS. From the command line, in the editor's order:
rem C:\msys64 when Wonderful is in it, else duality's own toolchain\msys64 (the full zip).

setlocal
set MSYSTEM=UCRT64
set CHERE_INVOKING=1
rem Set in some Git Bash shells to start cmd.exe; MSYS2 would then hand g++ paths it can't read (/c/...).
set MSYS2_ARG_CONV_EXCL=
set MSYS_NO_PATHCONV=
if not defined DL_MSYS2 if exist "C:\msys64\opt\wonderful\toolchain\gcc-arm-none-eabi\bin" set "DL_MSYS2=C:\msys64"
rem The bundled MSYS2 keeps its home inside its folder: without HOME its shell makes one there.
if not defined DL_MSYS2 if exist "%~dp0..\toolchain\msys64\usr\bin\bash.exe" (
    set "DL_MSYS2=%~dp0..\toolchain\msys64"
    set HOME=
)
if not defined DL_MSYS2 set "DL_MSYS2=C:\msys64"
if not defined WONDERFUL_TOOLCHAIN set WONDERFUL_TOOLCHAIN=/opt/wonderful
if not defined BLOCKSDS set BLOCKSDS=%WONDERFUL_TOOLCHAIN%/thirdparty/blocksds/core

rem DUALITY is this script's engine (a game's Makefile may name none: one made by the editor lives
rem anywhere); an argument DUALITY=... after it, as the editor passes, wins.
set "DL_ENGINE=%~dp0.."
"%DL_MSYS2%\usr\bin\bash.exe" -lc "export PATH=$WONDERFUL_TOOLCHAIN/bin:$PATH; make -j%NUMBER_OF_PROCESSORS% -Otarget DUALITY=$(cygpath -u $DL_ENGINE) %*"
