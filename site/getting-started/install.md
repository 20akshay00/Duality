# Install

duality comes as a zip with the editor and the engine inside. The full zip also carries the compilers
that turn C++ into a DS program, so there's nothing else to set up on Windows.

## The full zip

1. Download the zip for your system from the
   [releases page](https://github.com/20akshay00/Duality/releases). Take the one whose name ends in
   `-full.zip`. If no release is listed there yet, use [your own toolchain](#your-own-toolchain) below.
2. Unzip it into a folder whose path has no spaces, such as `C:\duality`.
3. Start `duality-editor` in the folder `build/editor`.

| System | What else you need |
|---|---|
| Windows | nothing |
| Linux (Ubuntu 22.04 or newer) | `g++` and `make` from your package manager |
| macOS | [Homebrew](https://brew.sh), then `brew install sdl3 pkgconf make coreutils` |

On Linux and macOS the editor sets up its compilers the first time it starts, which takes about a minute
and needs no internet. Everything stays inside duality's own folder, and Edit > Remove toolchain
deletes the compilers again. The Linux and macOS versions have had little use so far, so please report
what breaks.

When the editor opens you see the project list. Choose Open project, pick the folder
`examples/showcase`, and press F5. The editor compiles the whole engine the first time, starting when
the project opens, which can take ten minutes or more. The Inspector and the Play bar count the files. Then a window opens with the DS's
two screens in it, and duality works. If it doesn't, see [When something goes wrong](troubleshooting.md).

## A code editor

Scripts open in a code editor of your choice. duality uses [Visual Studio Code](https://code.visualstudio.com)
if you don't choose one. For another, set its command under Edit > Editor settings.

## An emulator

Play runs your game on the PC at first, through duality's model of the DS hardware. An emulator is a second
opinion that runs the real DS program, so get one before you show a game to anyone.

Install [melonDS](https://melonds.kuribo64.net) or [DeSmuME](https://desmume.org) and tell the editor where
it is under Edit > Editor settings. Then pick it in the list beside the Play button.

## Your own toolchain

You need this only if you'd rather manage the compilers yourself, or want to change duality itself.
A DS program is built by [BlocksDS](https://blocksds.skylyrac.net), and the editor by an
ordinary C++20 compiler with [SDL3](https://libsdl.org).

### Windows

1. Install [MSYS2](https://www.msys2.org) at `C:\msys64`.
2. Inside it, install the [Wonderful toolchain](https://wonderful.asie.pl/docs/getting-started/), then
   BlocksDS from its own package repository. If the first command only updates `wf-pacman`, run it again:

   ```sh
   wf-pacman -Syu wf-tools
   wf-config repo enable blocksds
   wf-pacman -Syu
   wf-pacman -S blocksds-toolchain
   ```

3. In MSYS2's UCRT64 shell, install the PC's compiler and libraries:

   ```sh
   pacman -S make mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-sdl3 \
             mingw-w64-ucrt-x86_64-pkgconf mingw-w64-ucrt-x86_64-clang
   ```

4. In the same shell, go to the duality folder and download inklecate, which compiles conversations.
   `examples/showcase` needs it, and so does any game with a story in it:

   ```sh
   bash tools/toolchain/inklecate.sh windows
   ```

5. From the duality folder, in an ordinary command prompt, build the editor and start it:

   ```sh
   tools\editor.cmd examples\showcase
   ```

### Linux and macOS

1. Install Wonderful and BlocksDS as above, under `/opt/wonderful`.
2. Install a C++20 compiler and GNU make. Linux also needs CMake and the X11, Wayland and sound headers, to
   build SDL3 from duality's copy; [its README](https://github.com/20akshay00/Duality/blob/main/third_party/sdl3/README.md)
   lists Ubuntu's packages. macOS needs the Homebrew packages in the table above, and `gmake`
   in place of `make`.
3. From the duality folder, download inklecate, which compiles conversations, with
   `bash tools/toolchain/inklecate.sh linux`, or `mac` in place of `linux`.
4. Build the editor and start it:

   ```sh
   make -f editor.mk && build/editor/duality-editor examples/showcase
   ```

Next, the few ideas every duality game is built from.
