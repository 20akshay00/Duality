@echo off
rem Build the project in the current directory and run it.
rem   run              DS build in melonDS (accurate; use day to day), starting in START_SCENE
rem   run level3       start in scene "level3" instead
rem   run desmume      DeSmuME (has VRAM / OAM / memory viewers for debugging)
rem   run pc           the PC host (SDL window; see docs/learning/pc-host.html)
rem   run pc level3    the PC host, starting in "level3" (no rebuild needed)
rem   run replay ARGS  the PC host with no window, here until it ends: ARGS go to it as they are, and its
rem                    exit code comes back (--input, --frames, --capture, --print, --scene;
rem                    site/internals/pc-host.md, "Replays"). In PowerShell quote "60,120". Its saves go to
rem                    build\replay-saves, emptied first, unless DUALITY_SAVE_DIR names a folder.
rem   run step ARGS    a program plays the game a few frames at a time, with JSON requests on stdin and answers
rem                    on stdout (site/internals/pc-host.md, "Stepping"): the build's lines go to stderr. ARGS
rem                    are --scene, --record, --show; saves as in run replay.
rem Emulators are expected beside the duality folder (dsbrew\emulators\melonDS\melonDS.exe,
rem dsbrew\emulators\desmume\DeSmuME.exe); set MELONDS / DESMUME to override.
rem Projects call this through their own run.cmd.

setlocal
if not defined MELONDS set "MELONDS=%~dp0..\..\emulators\melonDS\melonDS.exe"
if not defined DESMUME set "DESMUME=%~dp0..\..\emulators\desmume\DeSmuME.exe"

rem The PC host uses DLLs from MSYS2 (SDL3, the C++ runtime's threads): the MSYS2 tools/build.cmd picks.
set "HOST_MSYS2=%DL_MSYS2%"
if not defined HOST_MSYS2 if exist "C:\msys64\opt\wonderful\toolchain\gcc-arm-none-eabi\bin" set "HOST_MSYS2=C:\msys64"
if not defined HOST_MSYS2 if exist "%~dp0..\toolchain\msys64\usr\bin\bash.exe" set "HOST_MSYS2=%~dp0..\toolchain\msys64"
if not defined HOST_MSYS2 set "HOST_MSYS2=C:\msys64"

if /i "%~1"=="replay" goto replay
if /i "%~1"=="step" goto step

set "EMULATOR=%MELONDS%"
set "TARGET=ds"
set "SCENE="
:args
if "%~1"=="" goto run
if /i "%~1"=="desmume" (
    set "EMULATOR=%DESMUME%"
) else if /i "%~1"=="pc" (
    set "TARGET=pc"
) else (
    set "SCENE=%~1"
)
shift
goto args

:run
if "%TARGET%"=="pc" goto pc

set "BUILDARGS="
if defined SCENE set "BUILDARGS=START_SCENE=%SCENE%"
call "%~dp0build.cmd" %BUILDARGS% || exit /b 1
for %%f in (*.nds) do start "" "%EMULATOR%" "%%~ff"
exit /b 0

:pc
call "%~dp0build.cmd" pc || exit /b 1
set "PATH=%HOST_MSYS2%\ucrt64\bin;%PATH%"
set "PCARGS="
if defined SCENE set "PCARGS=--scene %SCENE%"
for %%f in (build\pc\*.exe) do start "%%~nf" "%%~ff" %PCARGS%
exit /b 0

rem %* keeps the commas of --capture 60,120, which %1 %2 and for /f would split: all of it but the first word.
:replay
set "ALL=%*"
set "REPLAYARGS=%ALL:*replay=%"
call "%~dp0build.cmd" pc || exit /b 1
goto host

rem The build must not read the requests, nor write among the answers.
:step
set "ALL=%*"
set "REPLAYARGS=--step %ALL:*step=%"
call "%~dp0build.cmd" pc <nul 1>&2 || exit /b 1

:host
set "PATH=%HOST_MSYS2%\ucrt64\bin;%PATH%"
for %%f in (build\pc\*.exe) do set "HOST=%%~ff"
if not defined DUALITY_SAVE_DIR (
    if exist build\replay-saves rmdir /s /q build\replay-saves
    set "DUALITY_SAVE_DIR=build\replay-saves"
)
"%HOST%" %REPLAYARGS%
exit /b %errorlevel%
