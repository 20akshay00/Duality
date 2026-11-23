@echo off
rem Build the DS project in the current directory, then open its ROM in an emulator.
rem   run            melonDS (accurate; use day to day)
rem   run desmume    DeSmuME (has VRAM / OAM / memory viewers for debugging)
rem Emulators are expected next to the duality folder (dsbrew\melonDS.exe,
rem dsbrew\DeSmuME.exe); set MELONDS / DESMUME to override.
rem Projects call this through their own run.cmd.

setlocal
if not defined MELONDS set "MELONDS=%~dp0..\..\melonDS.exe"
if not defined DESMUME set "DESMUME=%~dp0..\..\DeSmuME.exe"

call "%~dp0build.cmd" || exit /b 1

set "EMULATOR=%MELONDS%"
if /i "%~1"=="desmume" set "EMULATOR=%DESMUME%"

for %%f in (*.nds) do start "" "%EMULATOR%" "%%~ff"
