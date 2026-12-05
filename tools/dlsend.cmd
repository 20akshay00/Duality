@echo off
rem Send a build to a DSi running dlrun.nds over Wi-Fi (docs/remote-run.html, step R1).
rem   dlsend GAME.nds [--code NNNN] [--to ADDRESS]
rem   dlsend --find
rem Builds build\tools\dlsend.exe first when its sources changed.
setlocal
set MSYSTEM=UCRT64
set CHERE_INVOKING=1
pushd "%~dp0.."
C:\msys64\usr\bin\bash.exe -lc "make -s -f link/dlsend.mk"
if errorlevel 1 (popd & exit /b 1)
popd
"%~dp0..\build\tools\dlsend.exe" %*
