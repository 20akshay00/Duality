# Releases: builds, toolchain packages and crash reports

A release is a set of zips for Windows, Linux and macOS, built by the CI workflow
(`.github/workflows/build.yml`) and attached to a GitHub release. Each system has a slim zip, which
uses a toolchain the user installed, and a full zip, which carries the toolchain with it. Every zip
holds the editor built for release, `dlsend`, and `dlreceive.nds` in `dsi_link/receive/`, the program that
receives builds on a DSi. The release page also has `dlreceive.nds` on its own. A released
editor writes a log and, when it crashes, a report that the maintainer can turn into source lines.

## The toolchain in the full zips

The toolchain lives in one folder beside the engine, `toolchain/`, ignored by git. Removing that
folder removes all of it. Nothing goes outside it: no changes to PATH or the registry, no Start Menu
entries, no files in the home folder and no administrator rights. A toolchain the user installed
(`C:\msys64`, `/opt/wonderful`) is used when present and never touched. Nothing is downloaded.

- On Windows, the zip carries a private MSYS2 with Wonderful, BlocksDS and the UCRT64 compiler
  installed in `toolchain/msys64`. MSYS2 holds no absolute paths, so it runs wherever it is unzipped.
- On Linux and macOS, installed binaries hold absolute paths, so the zip carries Wonderful's
  bootstrap and package files instead. The first build installs them offline into
  `toolchain/wonderful`, and on macOS rewrites the paths and signs the files again. The PC host uses
  the system's compiler.
- `toolchain/toolchain.lock` lists each package's name, version and SHA-256. A release keeps the
  toolchain it was tested with, and the editor's Reinstall toolchain repeats the first-run step from
  the files in the zip. Moving to a newer toolchain is the maintainer's work.
- Before zipping, CI deletes what no build uses (package caches, translations, manuals, GCC libraries
  for CPUs the DS lacks), then builds the showcase for the DS and the PC from the stripped tree. A cut
  stays only if both builds pass. The Windows toolchain shrinks from 1.55 GB to about 1.05 GB.
- The full zips distribute GPL binaries (GCC, binutils), so each release also holds their source
  archives.
- Every full zip carries inklecate, ink's compiler, a .NET program of about 60 MB, pinned by SHA-256.

## Linux builds

A Linux release runs on Ubuntu 22.04 and newer with nothing installed but `g++` and `make`. A program
linked on one system runs only where glibc is the same age or newer, so CI builds the release in an
Ubuntu 22.04 container with GCC 11. Every ROM build also compiles dlscene with the game's scripts, so
a PC compiler is needed even for a DS-only game, and GCC 11 compiles all of duality's PC code.

SDL3's source is committed in `third_party/sdl3/`, trimmed to what the build reads, and linked
statically into the editor and the PC host on Linux. SDL3 opens X11, Wayland and the sound servers
with `dlopen` at start, so the static copy still uses the system's own, and the editor needs only
libc and libm. The release zip carries the built `libSDL3.a`, so a user's PC host build needs neither
CMake nor the X11 headers. Windows and macOS use their package's SDL3.

## The release editor

The release zips carry the editor built with `PROFILE=release` (`-O2`, no UBSan) and stripped of its
debug info by `tools/package_release.sh`. Debug info was 93 % of the Linux editor's 211 MB, and
nothing reads it at run time. Local builds keep the development profile, with debug info and UBSan
traps, which stops at undefined behaviour. The exception is the per-pixel code: the PC's models of
the DS display (`platform/pc/ds_display/`) and the 3D view's own pass are built at `-O2` without
UBSan in every profile but debug, as the PC host builds them, because at `-O1` with UBSan they took
about twice as long. The tests still build them with UBSan.

## Logs and crash reports

The editor writes every line the Output panel shows to `build/logs/editor.log` in the duality
folder, with its time and level, flushed as it is written. At each start the old logs move along, up
to `editor.4.log`, because a crash often shows only at the next start. The log's first line names
the build, from `git describe`, and the log opens before SDL starts, so a failure in `SDL_Init` is in
it too.

Right after the log opens, the editor installs a crash handler (`platform/pc/crash_report/`): signal
handlers on Linux and macOS, on a stack of their own so a stack overflow is caught too, and an
unhandled-exception filter on Windows. The handler writes `build/crash-reports/editor-DATE-TIME.txt`
with the crash, the faulting address, the load address, the return addresses, the version and the
log's last 4 KB. It uses only system calls on buffers prepared at start, because the crashed thread
may hold the heap's or stdio's lock. On Windows the return addresses come from unwinding the crash's
own registers with the unwind tables GCC writes, so the first frame is the crashed function. The next
start offers the newest report once, with the address for GitHub issues and a note that it holds
paths. Reports stay on the machine.

The PC host has the same handler and writes its report to the terminal, or to the Output panel when
the editor ran it. `core::panic` ends with exit code 3, so a panic is never reported as a crash.

Each release keeps its unstripped editor in a symbols zip, attached to the GitHub release but not to
the users' zips. `tools/crash_lines.sh REPORT EDITOR` turns a user's report into source lines with
`addr2line` (Linux, Windows) or `atos` (macOS), taking 1 off every return address, which points
after its call. The tool warns when the editor does not contain the report's version, since another
build gives wrong lines that look right. CI runs `tools/crash_test.sh` on each system's zip: it
crashes the stripped editor on purpose and checks that the report leads to the right function.

## Decisions

**Nothing outside one folder.** The toolchain, logs and reports stay inside the duality folder, so
deleting it removes everything, and a user's own installs are never changed. This was the maintainer's
condition for shipping a toolchain at all.

**The toolchain a release was tested with, forever.** A release never updates its toolchain, so a
game that built once keeps building. The cost is that moving to a newer BlocksDS is maintainer work
and a new release.

**Fonts as generated arrays.** The monitor's fonts are compiled in as arrays that `tools/embed_bytes`
writes. Keeping C23's `#embed` would have meant building the
release editor with a recent clang aimed at an old glibc, one more tool in CI, and an editor that
still could not be built from source with GCC 11.

**SDL3's source in the repository.** Builds work offline, and the code is reviewed like other
vendored code. A script that downloaded a pinned archive would have kept the repository smaller, by
about 34 MB, and made the first build need the network.

**Ubuntu 22.04 as the floor.** It is the system the maintainer tests on. AlmaLinux 8 would also have
covered Ubuntu 20.04 and Debian 11, at the cost of an add-on GCC, Wayland and xkbcommon libraries
older than SDL3 may accept, and no machine to test on.

**Stripped editors with symbols kept aside.** Users download a small editor, and the maintainer can
still read a crash from it with the matching symbols zip.

## Folders

- `.github/workflows/build.yml`: the CI build and the release zips
- `tools/package_release.sh`, `tools/toolchain/`: packing, the toolchain's lock and first-run install
- `third_party/sdl3/`: the vendored SDL3 and `sdl3.mk`
- `tools/embed_bytes/`: binary files as arrays
- `editor/output_log/`: the log file and the crash-report folder
- `duality/platform/pc/crash_report/`: the crash handler and the report's text
- `tools/crash_lines.sh`, `tools/crash_test.sh`: reports into source lines, and the check in CI
