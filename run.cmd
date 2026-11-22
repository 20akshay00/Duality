@echo off
rem Build, then launch the ROM in an emulator.
rem Usage: run            -> melonDS (accurate, use day to day)
rem        run desmume    -> DeSmuME (has VRAM/OAM/memory viewers for debugging)

setlocal
cd /d "%~dp0"
call "%~dp0build.cmd" || exit /b 1

if /i "%~1"=="desmume" (
    start "" "%~dp0..\DeSmuME.exe" "%~dp0crossfire.nds"
) else (
    start "" "%~dp0..\melonDS.exe" "%~dp0crossfire.nds"
)
