@echo off
rem Build the DS project in the current directory, then open its ROM in an emulator.
rem   run              melonDS (accurate; use day to day), starting in START_SCENE
rem   run level3       start in scene "level3" instead (rebuilds scenes.cpp only)
rem   run desmume      DeSmuME (has VRAM / OAM / memory viewers for debugging)
rem   run desmume level3
rem Emulators are expected next to the duality folder (dsbrew\melonDS.exe,
rem dsbrew\DeSmuME.exe); set MELONDS / DESMUME to override.
rem Projects call this through their own run.cmd.

setlocal
if not defined MELONDS set "MELONDS=%~dp0..\..\melonDS.exe"
if not defined DESMUME set "DESMUME=%~dp0..\..\DeSmuME.exe"

set "EMULATOR=%MELONDS%"
set "BUILDARGS="
:args
if "%~1"=="" goto build
if /i "%~1"=="desmume" (
    set "EMULATOR=%DESMUME%"
) else (
    set "BUILDARGS=START_SCENE=%~1"
)
shift
goto args

:build
call "%~dp0build.cmd" %BUILDARGS% || exit /b 1

for %%f in (*.nds) do start "" "%EMULATOR%" "%%~ff"
