@echo off
rem Send a build to a DSi running dlreceive.nds or a debug build over Wi-Fi (docs/learning/remote-run.html).
rem   dlsend GAME.nds [--code NNNN] [--to ADDRESS] [--watch [--frames]]
rem   dlsend --watch [--frames]
rem   dlsend --find
rem Builds build\tools\dlsend.exe first when its sources changed.
setlocal
set MSYSTEM=UCRT64
set CHERE_INVOKING=1
pushd "%~dp0.."
C:\msys64\usr\bin\bash.exe -lc "make -s -f dsi_link/send/dlsend.mk"
if errorlevel 1 (popd & exit /b 1)
popd
"%~dp0..\build\tools\dlsend.exe" %*
