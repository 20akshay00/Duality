<p align="center">
  <img src="docs/media/banner.svg" alt="Duality: a general purpose game engine for the Nintendo DS" width="100%">
</p>

<p align="center">
  <a href="LICENSE"><img alt="License: MIT" src="https://img.shields.io/badge/license-MIT-ff74b0?style=flat-square"></a>
  <img alt="Nintendo DS and DSi" src="https://img.shields.io/badge/target-DS%20%C2%B7%20DSi-57d4e5?style=flat-square">
  <img alt="C++20" src="https://img.shields.io/badge/C%2B%2B-20-a29dae?style=flat-square">
  <img alt="Status: WIP" src="https://img.shields.io/badge/status-work%20in%20progress-f2c55c?style=flat-square">
  <a href="#ai-disclosure"><img alt="Built with" src="https://img.shields.io/badge/-built%20with-555?style=flat-square"><img alt="Claude Opus 5.5" src="https://img.shields.io/badge/-Claude%20Opus%205.5-D97757?style=flat-square&logo=claude&logoColor=white"></a>
</p>

> [!WARNING]
> This codebase was largely vibe-coded using Claude Opus 5.5, with some oversight involved only in decisions involving the overall architecture. See [AI disclosure](#ai-disclosure).

**Duality is a [Godot](https://godotengine.org)-style game engine for developing 2D and 3D games on the
Nintendo DS.** It handles the hardware for you and steps aside when you want to handle it yourself.

<p align="center">
  <img src="docs/media/editor.png" alt="The Duality editor" width="100%"><br>
  <sub>The editor: scene tree, canvas with the DS screen, inspector, project files.</sub>
</p>

<br>

<img src="docs/media/section-features.svg" alt="Features" width="100%">

<img src="docs/media/features.png" alt="Features: a full editor; scenes and signals; dual-screen layouts; 2D hardware; 3D (in progress); physics; GUI and text; sound; dialogue written in ink; game data; a PC host for debugging; play on a DSi over Wi-Fi" width="100%">

Game logic is C++, written as classes that read like Godot scripts:

```cpp
class Walker : public CharacterBody2D
{
    DL_NODE(Walker, CharacterBody2D)

public:
    /// Running speed, in pixels per frame.
    fx12 runSpeed = 2;
    /// The upward speed a jump starts with, in pixels per frame.
    fx12 jumpSpeed = 5;

    void process() override
    {
        velocity.x = input::axis("left", "right") * runSpeed;
        velocity.y += fx12::fromRaw(1024); // gravity: 0.25 px per frame, each frame
        if (isOnFloor() && input::pressed("jump"))
            velocity.y = -jumpSpeed;
        moveAndSlide();
    }
};
```

<br>

<img src="docs/media/section-start.svg" alt="Getting started" width="100%">

You need [BlocksDS](https://blocksds.skylyrac.net) for the ROMs and a C++20 compiler with
[SDL3](https://libsdl.org) for the editor and the PC host. The editor's Play button runs the game in
[melonDS](https://melonds.kuribo64.net) or [DeSmuME](https://desmume.org); set their paths, or add
other emulators, under Edit > Editor settings.

The easiest start is a release's full zip (its name ends in `-full.zip`), which carries the toolchain.
Unzip it into a folder whose path has no spaces, open `build/editor/duality-editor`, open
`examples/showcase` and press Play. The toolchain lives in Duality's `toolchain/` folder and nowhere
else; Edit > Remove toolchain deletes it. The smaller zip, without `-full`, is for people who have
their own toolchain.

### Windows

The full zip needs nothing else. To set up a toolchain yourself, install [MSYS2](https://www.msys2.org)
at `C:\msys64`, then the [Wonderful toolchain](https://wonderful.asie.pl/docs/getting-started/) inside
it, BlocksDS with `wf-pacman -S blocksds-toolchain`, and the UCRT64 packages `gcc`, `sdl3` and
`pkgconf` (`clang` too, for the editor's reference docs). The scripts in `tools/` start MSYS2 for you:

```sh
tools\editor.cmd examples\showcase   # build and open the editor on a project
cd examples\showcase
build                                # build the ROM
run                                  # build and open in melonDS; run pc for the PC host
tools\test.cmd                       # the tests, from the repository folder
```

### Linux

With the full zip, the editor installs the toolchain on its first start (about a minute, offline);
you still need `g++` (or clang) and GNU make from your package manager. To set up a toolchain
yourself, install Wonderful and BlocksDS as on Windows, under `/opt/wonderful`. The first build
compiles SDL3 from `third_party/sdl3`, which needs CMake and the X11, Wayland and sound headers; its
README lists Ubuntu's packages. The release runs on Ubuntu 22.04 and newer, where CI builds and
checks it.

```sh
make -f editor.mk && build/editor/duality-editor examples/showcase
cd examples/showcase
make                                 # build the ROM, showcase.nds
make pc && ./build/pc/showcase       # the PC host
bash tools/test.sh                   # the tests, from the repository folder
```

### macOS

As on Linux, the full zip's editor installs the toolchain on its first start. Also run
`brew install sdl3 pkgconf make coreutils`, then use `gmake` or put Homebrew's `gnubin` first on
`PATH`. To set up a toolchain yourself, install Wonderful and BlocksDS under `/opt/wonderful`. The
commands are the same as on Linux.

Linux and macOS builds have seen little use so far; please report what breaks.

A game is a folder with a `project.json`, scripts in `source/`, scenes in `scenes/` and a two-line
Makefile (`DUALITY ?= ../duality` and `include $(DUALITY)/duality.mk`). The folder can live anywhere:
the editor tells the build where Duality is, and the path in the Makefile only matters when you run
`make` yourself (or pass `DUALITY=/path/to/duality`). Copy an example to start.

The [documentation site](site/index.md) walks through a first project and has the class reference.

**Status:** 2D is mostly complete; 3D is in development and APIs still change. Tested on melonDS,
DeSmuME and a DSi.

<br>

<a id="ai-disclosure"></a>
<img src="docs/media/section-ai.svg" alt="AI disclosure" width="100%">

This codebase was largely vibe-coded using Claude Opus 5.5. I don't claim credit for it beyond generally guiding the architecture and reviewing very loosely; I have not looked at the code line by line.

My goal was to quickly get it to a state where I can write my own games by hand within this Godot-like interface. Most of my intervention went into making sure that all the hardware capabilities of the system were exposed to the user in a flexible manner.

<br>

<img src="docs/media/section-before.svg" alt="Before Duality" width="100%">

These open engines and libraries made DS games easier long before AI could write code for anyone, and the
people behind them learned the hardware the hard way. Thank you.

**3D**
- [Nitro Engine](https://github.com/AntonioND/nitro-engine) by AntonioND
- [StarDust DS](https://github.com/Yackerw/StarDust-DS) by Yackerw (DS and PC)
- [libnds3d](https://sourceforge.net/projects/libnds3d/)

**2D**
- [PAlib](https://www.gamebrew.org/wiki/PA_lib), the library many people learned DS homebrew with
- [NightFox's Lib](https://github.com/knightfox75/nds_nflib) by KnightFox
- [µLibrary](https://www.gamebrew.org/wiki/ΜLibrary) by Brunni and
  [Easy GL2D DS](https://gamebrew.org/wiki/Easy_GL2D_DS) by Relminator (2D drawn with the 3D hardware)

**Editors and scripting**
- [DS Game Maker](https://digitaldesigndude.github.io/DSGM-Resource-Site/about.html) and
  [dsgmLib](https://github.com/CTurt/dsgmLib) by CTurt, the library it writes code for
- [MicroLua DS](https://sourceforge.net/projects/microlua) (games in Lua)

<br>

<img src="docs/media/section-license.svg" alt="License" width="100%">

MIT; see [LICENSE](LICENSE). Third-party code, referenced projects and asset credits are in
[CREDITS.md](CREDITS.md).
