@echo off
rem Run duality's run-time unit tests on the PC (see tools/test.sh).
setlocal
set MSYSTEM=UCRT64
set CHERE_INVOKING=1
cd /d "%~dp0.."
C:\msys64\usr\bin\bash.exe -lc "bash tools/test.sh"
