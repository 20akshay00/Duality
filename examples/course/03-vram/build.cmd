@echo off
rem Build this project:  build  /  build clean
cd /d "%~dp0"
call "%~dp0..\..\..\tools\build.cmd" %*
