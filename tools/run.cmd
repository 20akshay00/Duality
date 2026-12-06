@echo off
rem Build the project in the current directory and run it.
rem   run              DS build in melonDS (accurate; use day to day), starting in START_SCENE
rem   run level3       start in scene "level3" instead
rem   run desmume      DeSmuME (has VRAM / OAM / memory viewers for debugging)
rem   run pc           the PC host (SDL window; see docs/learning/pc-host.html)
rem   run pc level3    the PC host, starting in "level3" (no rebuild needed)
rem Emulators are expected beside the duality folder (dsbrew\emulators\melonDS\melonDS.exe,
rem dsbrew\emulators\desmume\DeSmuME.exe); set MELONDS / DESMUME to override.
rem Projects call this through their own run.cmd.

setlocal
if not defined MELONDS set "MELONDS=%~dp0..\..\emulators\melonDS\melonDS.exe"
if not defined DESMUME set "DESMUME=%~dp0..\..\emulators\desmume\DeSmuME.exe"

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
rem The PC host uses DLLs from MSYS2 (SDL3, the C++ runtime's threads).
set "PATH=C:\msys64\ucrt64\bin;%PATH%"
set "PCARGS="
if defined SCENE set "PCARGS=--scene %SCENE%"
for %%f in (build\pc\*.exe) do start "%%~nf" "%%~ff" %PCARGS%
