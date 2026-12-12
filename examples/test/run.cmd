@echo off
rem Build this game and run it:  run  /  run desmume  /  run pc
rem The engine is the one the duality editor last started from: it writes its folder to
rem %APPDATA%\duality\editor\engine_folder.txt. Set DUALITY_ENGINE to use another.
setlocal
cd /d "%~dp0"
set "RECORD=%APPDATA%\duality\editor\engine_folder.txt"
if not defined DUALITY_ENGINE if exist "%RECORD%" for /f "usebackq delims=" %%e in ("%RECORD%") do set "DUALITY_ENGINE=%%e"
if not defined DUALITY_ENGINE (
    echo No duality engine found: start the duality editor once, so it records its folder.
    exit /b 1
)
call "%DUALITY_ENGINE%\tools\run.cmd" %*
