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
  <img src="docs/media/editor.png" alt="The Duality editor" width="100%">
</p>

<br>

<img src="docs/media/section-features.svg" alt="Features" width="100%">

<img src="docs/media/features.png" alt="Features: a full editor; scenes and signals; dual-screen layouts; 2D hardware; 3D; physics; GUI and text; sound; dialogue written in ink; game data; a PC host for debugging; play on a DSi over Wi-Fi" width="100%">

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

You make a DS game on your PC. The DS has a different kind of processor, so your C++ code has to go through
a *toolchain*: the compiler and related programs that turn code into something the console can run.
Duality uses [BlocksDS](https://blocksds.skylyrac.net), a free toolchain for DS homebrew, which also has the basic libraries for the console's hardware.

What comes out is a *ROM*, a single `.nds` file with the whole game in it. You can play it in an *emulator*, a
PC program that imitates the console, or on a real one: a DS needs a flashcart, which is a cartridge that
loads games from a memory card, and a DSi can load them from its SD card once it has been modded. The
[DSi modding guide](https://dsi.cfw.guide) walks you through that, and the
[DS-Homebrew wiki](https://wiki.ds-homebrew.com) covers running homebrew on the other consoles.

Duality can also build your game as an ordinary PC program, called the *PC host*, for trying things out
quickly.

### Installing

The easiest start is a release's full zip, which carries the editor, the engine and the toolchain. Take the
one for your system whose name ends in `-full.zip` from the
[releases page](https://github.com/20akshay00/Duality/releases). If none is listed there yet, build
Duality from source as described below.

1. Unzip it into a folder whose path has no spaces.
2. Open `build/editor/duality-editor`.
3. Open the project `examples/showcase` and press Play. The editor starts compiling the engine as soon as
   the project opens, and the first Play compiles it again for the game itself. Together that can take ten
   minutes or more. The editor counts the files, and later builds reuse them.

On Windows the full zip needs nothing else. On Linux you also need `g++` and `make`, and on macOS a few
[Homebrew](https://brew.sh) packages; [Install](site/getting-started/install.md) lists them. The
toolchain stays in Duality's own `toolchain/` folder, and Edit > Remove toolchain deletes it.

Play runs the game in the PC host at first. To run the ROM in an emulator, such as
[melonDS](https://melonds.kuribo64.net) or
[DeSmuME](https://desmume.org), install it and set its path under Edit > Editor settings.

### Building from source

You need [BlocksDS](https://blocksds.skylyrac.net) for the ROMs, and a C++20 compiler with
[SDL3](https://libsdl.org) for the editor and the PC host.
[Your own toolchain](site/getting-started/install.md#your-own-toolchain) has the steps for each system.
Then, on Windows:

```bat
tools\editor.cmd examples\showcase
```

On Linux, or on macOS with `gmake` in place of `make`:

```sh
make -f editor.mk && build/editor/duality-editor examples/showcase
```

A game also builds without the editor, from its own folder:

|                  | Windows  | Linux and macOS                  |
| ---------------- | -------- | -------------------------------- |
| Build the ROM    | `build`  | `make`                           |
| Run it on the PC | `run pc` | `make pc && ./build/pc/showcase` |

Linux and macOS builds have seen little use so far; please
[report what breaks](https://github.com/20akshay00/Duality/issues).

### Where to go next

A game is a folder with a `project.json`, scripts in `source/`, scenes in `scenes/` and a two-line
Makefile (`DUALITY ?= ../duality` and `include $(DUALITY)/duality.mk`). The folder can live anywhere:
the editor tells the build where Duality is, and the path in the Makefile only matters when you run
`make` yourself (or pass `DUALITY=/path/to/duality`). Copy an example to start.

The documentation is in [`site/`](site/index.md):

- [Your first scene](site/getting-started/index.md), then a whole 2D game in [Shelf Life](site/tutorial/index.md)
- [What Duality can do](site/features.md), feature by feature
- [The DS course](site/onboarding/index.md), on how the hardware works

It isn't online as a website yet. GitHub shows the pages without the class reference and the course's
interactive demonstrations, so some links there lead nowhere. The editor has the class reference under F1, and
[CONTRIBUTING.md](CONTRIBUTING.md#working-on-the-documentation) says how to build the whole site.

To change Duality itself, read [CONTRIBUTING.md](CONTRIBUTING.md).

<br>

<a id="ai-disclosure"></a>
<img src="docs/media/section-ai.svg" alt="AI disclosure" width="100%">

This codebase was largely vibe-coded using Claude Opus 5.5 and 5.6. I don't claim credit for it beyond generally guiding the architecture and reviewing very loosely; I have not looked at the code line by line.

My goal was to quickly get it to a state where I can write my own games by hand within this Godot-like interface. Most of my intervention went into making sure that all the hardware capabilities of the system were exposed to the user in a flexible manner.

<br>

<img src="docs/media/section-before.svg" alt="Before Duality" width="100%">

DS game development has been accessible in varying degrees far before AI could write code. A non-exhaustive account of these efforts have been listed below to acknowledge their role in making this project possible. 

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
