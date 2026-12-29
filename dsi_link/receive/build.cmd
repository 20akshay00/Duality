@echo off
rem Build dlreceive:  build  /  build clean  /  build pc (the screens on the PC, with made-up link values)
cd /d "%~dp0"
call "%~dp0..\..\tools\build.cmd" %*
