@echo off
rem Build and run the duality editor (docs/editor-plan.md).
rem   editor                  build, then open the last project
rem   editor GAME_FOLDER      build, then open that game (a folder with project.json)
rem   editor build            build only
rem   editor --new-game FOLDER TITLE [--agent-notes]   build, then make a game in FOLDER, with no window
setlocal
set MSYSTEM=UCRT64
set CHERE_INVOKING=1
pushd "%~dp0.."
rem The build's name (editor/app/editor_version.h), asked of Windows' git: the MSYS2 login shell below
rem sees only MSYS2's own programs, and git is rarely among them.
set "DL_VERSION="
for /f "delims=" %%v in ('git describe --always --dirty 2^>nul') do set "DL_VERSION=%%v"
C:\msys64\usr\bin\bash.exe -lc "make -f editor.mk -j%NUMBER_OF_PROCESSORS% -Otarget"
if errorlevel 1 (popd & exit /b 1)
popd
if /i "%~1"=="build" exit /b 0
rem The editor uses DLLs from MSYS2 (SDL3; the build also copies SDL3.dll beside the exe).
set "PATH=C:\msys64\ucrt64\bin;%PATH%"
"%~dp0..\build\editor\duality-editor.exe" %*
