<p align="center">
  <img src="docs/media/banner.svg" alt="duality: a general purpose game engine for the Nintendo DS" width="100%">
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

duality is a game engine for the Nintendo DS, heavily inspired by [Godot](https://godotengine.org).
It exists because there was no practical way to make Godot itself target the DS, so duality rebuilds
the parts I wanted directly on the DS hardware: a node tree, scenes, signals and an editor, with
scripts in C++. The same game also runs on the PC for debugging.

<p align="center">
  <img src="docs/media/editor.png" alt="The duality editor with the showcase's title scene open" width="100%"><br>
  <sub>The editor: scene tree, canvas with the DS screen, inspector, project files.</sub>
</p>

<table align="center">
  <tr>
    <td align="center"><img src="docs/media/title.png" width="200" alt="Showcase title: a mode 7 floor with display-capture trails"><br><sub>Mode 7 and display capture</sub></td>
    <td align="center"><img src="docs/media/lantern.png" width="200" alt="Showcase Lantern: a cave lit by window effects across both screens"><br><sub>One world across both screens</sub></td>
    <td align="center"><img src="docs/media/mirror.png" width="200" alt="Showcase Mirror: the bottom screen reflects the top"><br><sub>Rotation layers and translucency</sub></td>
  </tr>
  <tr>
    <td align="center"><img src="docs/media/platformer.png" width="200" alt="The platformer example"><br><sub>Tile maps and physics</sub></td>
    <td align="center"><img src="docs/media/gallery.png" width="200" alt="The gallery example: imported Aseprite art"><br><sub>Imported Aseprite art</sub></td>
    <td align="center"><img src="docs/media/cube.png" width="200" alt="The cube example: 3D meshes as nodes"><br><sub>3D nodes</sub></td>
  </tr>
</table>
<p align="center"><sub>Captured from the PC host. Each image shows both DS screens, top above bottom.</sub></p>

<br>

<img src="docs/media/section-features.svg" alt="Features" width="100%">

<table>
  <tr>
    <td align="center" width="33%"><img src="docs/media/icons/scene.png" width="48" height="48" alt=""><br><b>Scenes and signals</b><br><sub>Node tree, scene files, instances, signals, groups, tweens</sub></td>
    <td align="center" width="33%"><img src="docs/media/icons/screens.png" width="48" height="48" alt=""><br><b>Two screens</b><br><sub>One world across both, or a scene per screen</sub></td>
    <td align="center" width="33%"><img src="docs/media/icons/2d.png" width="48" height="48" alt=""><br><b>2D hardware</b><br><sub>Sprites, tile maps, mode 7, windows, scanline effects, Aseprite import</sub></td>
  </tr>
  <tr>
    <td align="center" width="33%"><img src="docs/media/icons/3d.png" width="48" height="48" alt=""><br><b>3D <i>(in progress)</i></b><br><sub>Meshes, cameras and textures on the DS's 3D engine</sub></td>
    <td align="center" width="33%"><img src="docs/media/icons/physics.png" width="48" height="48" alt=""><br><b>Physics</b><br><sub>Character, static and area bodies, raycasts, collision layers</sub></td>
    <td align="center" width="33%"><img src="docs/media/icons/gui.png" width="48" height="48" alt=""><br><b>GUI and text</b><br><sub>Pixel-font labels, buttons, sliders, containers, on-screen keyboard</sub></td>
  </tr>
  <tr>
    <td align="center" width="33%"><img src="docs/media/icons/sound.png" width="48" height="48" alt=""><br><b>Sound</b><br><sub>Music, effects, streamed music, microphone input</sub></td>
    <td align="center" width="33%"><img src="docs/media/icons/editor.png" width="48" height="48" alt=""><br><b>Editor</b><br><sub>Scene tree, canvas with both screens, inspector, undo, play button</sub></td>
    <td align="center" width="33%"><img src="docs/media/icons/pchost.png" width="48" height="48" alt=""><br><b>PC host</b><br><sub>Runs and debugs the game on the desktop through a model of the DS</sub></td>
  </tr>
</table>

A script is one C++ class in one header (from `examples/platformer`):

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

duality builds on Windows, Linux and macOS. Every system needs [BlocksDS](https://blocksds.skylyrac.net)
for the ROMs and a C++20 compiler with [SDL3](https://libsdl.org) for the editor and the PC host. The
editor's Play button runs the game in an emulator, [melonDS](https://melonds.kuribo64.net) and
[DeSmuME](https://desmume.org) to start with; add others or change their paths under Edit > Editor settings.

The easiest start is a release's full zip (its name ends in `-full.zip`), which carries the toolchain:
unzip it into a folder whose path has no spaces, open `build/editor/duality-editor`, open
`examples/showcase` and press Play. On Linux and macOS the editor installs the toolchain from the zip on
its first start (about a minute, offline), and you still need `g++` (or clang) and GNU make from your
package manager (on macOS also `pkg-config` and SDL3, as below). The toolchain lives in duality's `toolchain/` folder and
nowhere else; Edit > Remove toolchain deletes it. The smaller zip, without `-full`, is for people who
have their own toolchain.

To set up a toolchain yourself: on Windows, install [MSYS2](https://www.msys2.org) at `C:\msys64`, then the
[Wonderful toolchain](https://wonderful.asie.pl/docs/getting-started/) inside it, BlocksDS with
`wf-pacman -S blocksds-toolchain`, and the UCRT64 packages `gcc`, `sdl3` and `pkgconf` (`clang` too,
for the editor's reference docs). The scripts in `tools/` start MSYS2 for you:

```sh
tools\editor.cmd examples\showcase   # build and open the editor on a project
cd examples\showcase
build                                # build the ROM
run                                  # build and open in melonDS; run pc for the PC host
tools\test.cmd                       # the tests, from the repository folder
```

On Linux and macOS, install Wonderful and BlocksDS the same way, under `/opt/wonderful`, plus
`g++` (or clang) and GNU make from your package manager. On Linux the first build compiles SDL3 from
`third_party/sdl3`, which needs CMake and the X11, Wayland and sound headers; its README lists
Ubuntu's packages. On macOS: `brew install sdl3 pkgconf make coreutils`, then use `gmake` or put
Homebrew's `gnubin` first on `PATH`. Then call make directly:

```sh
make -f editor.mk && build/editor/duality-editor examples/showcase
cd examples/showcase
make                                 # build the ROM, showcase.nds
make pc && ./build/pc/showcase       # the PC host
bash tools/test.sh                   # the tests, from the repository folder
```

The Linux release runs on Ubuntu 22.04 and newer distributions, where CI builds and checks it. Linux
and macOS builds have seen little use so far; please report what breaks.

A game is a folder with a `project.json`, scripts in `source/`, scenes in `scenes/` and a two-line
Makefile (`DUALITY ?= ../duality` and `include $(DUALITY)/duality.mk`). The folder can live anywhere:
the editor tells the build where duality is, and the path in the Makefile only matters when you run
`make` yourself (or pass `DUALITY=/path/to/duality`). Copy an example to start.

<br>

<img src="docs/media/section-examples.svg" alt="Examples" width="100%">

| Example | Shows |
|---|---|
| [`showcase`](examples/showcase) | Hardware effects across both screens |
| [`catcher`](examples/catcher) | A small complete game |
| [`platformer`](examples/platformer) | Tile maps and a character |
| [`gallery`](examples/gallery) | Imported Aseprite art |
| [`screens`](examples/screens) | A scene per screen |
| [`cube`](examples/cube) | 3D nodes |

<br>

<img src="docs/media/section-docs.svg" alt="Documentation" width="100%">

[docs/architecture.md](docs/architecture.md) holds the design and roadmap. [docs/learning/](docs/learning) has
interactive study pages written while the engine was built, starting with [how the DS draws](docs/learning/ds-video.html) and
[scenes](docs/learning/scenes.html).

**Status:** 2D is mostly complete; 3D is in development and APIs still change. Tested on melonDS,
DeSmuME and a DSi.

<br>

<a id="ai-disclosure"></a>
<img src="docs/media/section-ai.svg" alt="AI disclosure" width="100%">

This codebase was largely vibe-coded using Claude Opus 5.5. I don't claim credit for it beyond generally guiding the architecture and reviewing very loosely; I have not looked at the code line by line.

My goal was to quickly get it to a state where I can write my own games by hand within this Godot-like interface. Most of my intervention went into making sure that all the hardware capabilities of the system were exposed to the user in a flexible manner.

## Before duality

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

## License

MIT; see [LICENSE](LICENSE). Third-party code, referenced projects and asset credits are in
[CREDITS.md](CREDITS.md).
