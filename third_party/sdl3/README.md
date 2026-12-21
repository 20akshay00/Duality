# SDL3

Simple DirectMedia Layer, a library for windows, input, sound and drawing, by Sam Lantinga and
contributors, https://libsdl.org, **zlib licence** (`LICENSE.txt`).

- Version: 3.4.22, tag `release-3.4.22` (commit 4efb4a0d9, `REVISION.txt`), from
  https://github.com/libsdl-org/SDL/releases/download/release-3.4.22/SDL3-3.4.22.tar.gz
  (SHA-256 60311d7eb782ba4db8dcf29c01c25e04071973a464a31dd96016dcdbe3ec9427).
- Files: `CMakeLists.txt`, `cmake/`, `include/`, `src/`, `wayland-protocols/`, `LICENSE.txt` and
  `REVISION.txt` from the archive, unmodified except six files with Windows line endings, which the
  repository stores as LF (`.gitattributes`). The tests, examples, docs, build scripts and the
  Android, Visual Studio and Xcode projects are left out. `sdl3.mk` is duality's.
- Used by: the editor and the PC host on Linux, linked statically (`sdl3.mk`; docs/architecture.md,
  "Portable Linux builds"). Windows and macOS use their package manager's SDL3. PC only, never in a ROM.

Building it needs CMake and, on Linux, the headers of X11 or Wayland and of the sound servers. SDL3
compiles support for each one it finds and opens its library with `dlopen` when it starts, so the
built program runs on a system that lacks some of them. On Ubuntu:

```sh
sudo apt install cmake libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxfixes-dev \
    libxss-dev libwayland-dev libxkbcommon-dev libdecor-0-dev libegl-dev libasound2-dev libpulse-dev \
    libudev-dev libdbus-1-dev
```

`sdl3.mk` turns off XTEST (synthetic input, for SDL's own tests), whose headers Ubuntu doesn't install
with the others. To update, replace the files above with a newer release's, then update the version,
commit and hash here and in CREDITS.md. `REVISION.txt` changes with each release, so the next build
rebuilds the library.
