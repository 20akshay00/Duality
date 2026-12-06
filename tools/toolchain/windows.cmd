@echo off
rem Installs the Windows full zip's toolchain into duality's toolchain\ (docs/toolchain-plan.md, D1):
rem a private MSYS2 in toolchain\msys64 with UCRT64's PC compiler and SDL3, and Wonderful with
rem BlocksDS at that MSYS2's /opt/wonderful. windows.sh then writes toolchain\toolchain.lock and
rem deletes what no build uses (D6). Downloads about 290 MB; nothing is written outside toolchain\.
rem The release workflow runs it; run it by hand only to rebuild that folder.

setlocal
cd /d "%~dp0..\.."
if exist toolchain\msys64 (
    echo toolchain\msys64 exists: delete it first.
    exit /b 1
)
if not exist toolchain mkdir toolchain

rem Windows 10's tar.exe hangs on .tar.xz, so MSYS2 comes as its self-extracting archive.
"%SystemRoot%\System32\curl.exe" -fsSL -o toolchain\msys2-base.sfx.exe https://repo.msys2.org/distrib/msys2-x86_64-latest.sfx.exe || exit /b 1
toolchain\msys2-base.sfx.exe -y -otoolchain >nul || exit /b 1

rem A clean start: without HOME the shell makes its home inside msys64 (Git Bash exports one in the
rem real home folder), and only System32 on PATH so no other MSYS2 or MinGW is found.
set HOME=
set "PATH=%SystemRoot%\System32"
set MSYSTEM=UCRT64
set CHERE_INVOKING=1
set MSYS2_PATH_TYPE=minimal
set "SH=toolchain\msys64\usr\bin\bash.exe"

rem The first start sets up the keyring. An update of MSYS2's core ends the shell, so -Syu runs twice.
"%SH%" -lc "pacman -Syu --noconfirm"
"%SH%" -lc "pacman -Syu --noconfirm" || exit /b 1
"%SH%" -l tools/toolchain/windows.sh || exit /b 1
