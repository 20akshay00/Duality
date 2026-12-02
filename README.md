<p align="center">
  <img src="docs/media/banner.svg" alt="duality: a general purpose game engine for the Nintendo DS" width="100%">
</p>

<p align="center">
  <a href="LICENSE"><img alt="License: MIT" src="https://img.shields.io/badge/license-MIT-ff74b0?style=flat-square"></a>
  <img alt="Nintendo DS and DSi" src="https://img.shields.io/badge/target-DS%20%C2%B7%20DSi-57d4e5?style=flat-square">
  <img alt="C++20" src="https://img.shields.io/badge/C%2B%2B-20-a29dae?style=flat-square">
  <img alt="Toolchain: BlocksDS" src="https://img.shields.io/badge/toolchain-BlocksDS-a29dae?style=flat-square">
  <img alt="Status: work in progress" src="https://img.shields.io/badge/status-work%20in%20progress-f2c55c?style=flat-square">
</p>

<p align="center">
  <b>Write DS games the way you'd write them in Godot:</b> nodes, scenes, signals and tweens.<br>
  The engine deals with the two screens, VRAM banks, OAM and fixed-point maths for you.
</p>

---

**duality** is a general purpose game engine for the Nintendo DS, inspired by
[Godot](https://godotengine.org): its node tree, scenes, signals and names carry over. A game is a tree of nodes
loaded from scene files. Each script is one C++ header with `ready()` and `process()`, and a desktop
editor lays out both screens. The same game also runs on the PC, through a model of the DS's video
hardware, so you can iterate, debug and profile without flashing a cartridge.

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
<p align="center"><sub>Captured from the PC host; each image is both DS screens, top above bottom.</sub></p>

```cpp
// source/walker.h: a script is one class in one header (from examples/platformer)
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
        velocity.x = (input::held("right") ? runSpeed : fx12(0)) - (input::held("left") ? runSpeed : fx12(0));
        velocity.y += fx12::fromRaw(1024); // gravity: 0.25 px per frame, each frame
        if (isOnFloor() && input::pressed("jump"))
            velocity.y = -jumpSpeed;
        moveAndSlide();
    }
};
```

## Features

**A Godot-shaped core**
- Node tree, scenes as JSON, instanced sub-scenes, groups, signals, tweens, `NodeRef<T>` exports
- One script per C++ header (`DL_NODE`); the build registers it, and its `///` comments become the editor's tooltips
- Input through named actions (`input.json`), including the touch screen and the microphone

**Both screens, done properly**
- A scene per screen, or one world across both; swap and move scenes between them at runtime
- Screen plans and VRAM bank recipes chosen for you; the hardware details stay in the platform layer
- Transitions, fades, `modulate` and screen slides on either screen

**2D, using all of the hardware**
- `Sprite2D`, `AnimatedSprite2D`, `TileMapLayer`, `Parallax2D`, `Background2D`, `Camera2D`, `CanvasLayer`, `zIndex` and y-sorting
- Mode 7, windows, per-scanline (HBlank) effects, translucency and display capture
- Art imported straight from Aseprite and PNG files (4bpp and 8bpp, animations, large scrolling backgrounds)

**3D** *(in progress)*
- `Node3D`, `Camera3D`, `MeshInstance3D` with Godot's maths types (`Vector3`, `Basis`, `Transform3D`, `Quaternion`) in fixed point
- All seven DS texture formats, including 4x4-compressed textures
- Recipes for 3D on one screen or both

**Gameplay systems**
- Physics bodies: `CharacterBody2D`, `StaticBody2D`, `Area2D`, `RayCast2D`, with collision layers
- GUI nodes: proportional pixel-font `Label`s, buttons, sliders, progress bars, box containers, an on-screen `Keyboard`
- Sound and music (Maxmod), chip sounds, music streamed from the ROM, microphone input
- Save data from a single `DL_SAVE` struct, plus the console's clock, battery, backlight and lid

**Tooling**
- **PC host** (SDL3): runs the game on your desktop with a model of the DS display and 3D engines; its renderer matches melonDS on 88 % of the pixels in the reference cube test, with exact colours
- **Resource monitor** (F4): sprites, VRAM, palettes, memory pools, sound and frame time, live, per screen
- **Editor** (Dear ImGui): a canvas showing the world and both DS screens, move/rotate/scale gizmos, scene tree, inspector, signals, undo, file browser, built-in docs, and one-click Play
- Debug in gdb with UBSan on the PC; unit tests for the engine and the editor's core

**Built for the hardware**
- No heap allocation during gameplay: pools and bump allocators that report clearly when they run out
- All gameplay maths in fixed point (`fx12`), never `float`
- Hot per-line and per-sample code measured on the DS, not the PC

## Quick start

duality builds on Windows with [MSYS2](https://www.msys2.org) at `C:\msys64`, the
[Wonderful toolchain](https://wonderful.asie.pl) and [BlocksDS](https://blocksds.skylyrac.net):

```sh
wf-pacman -S blocksds-toolchain
pacman -S mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-sdl3   # PC host and tests
pacman -S mingw-w64-ucrt-x86_64-clang                            # optional: editor reference docs
```

Then, from any example folder:

| Command | Does |
|---|---|
| `build` | Build the ROM (`build clean`, `build pc` for the PC host) |
| `run` | Build and open in melonDS (`run desmume`, `run pc`) |
| `tools\test.cmd` | Run the unit tests on the PC (from the repository root) |
| `tools\editor.cmd examples\platformer` | Build and open the editor (on Linux and macOS: `make -f editor.mk`) |

### Examples

| Example | Shows |
|---|---|
| [`showcase`](examples/showcase) | The hardware tour: mode 7, windows, line effects, translucency, display capture, both screens together |
| [`catcher`](examples/catcher) | A small complete game: spawning, signals, collision, text, sound |
| [`platformer`](examples/platformer) | Tile maps, a `CharacterBody2D`, a camera |
| [`bricks`](examples/bricks) | A physics test game |
| [`gallery`](examples/gallery) | Imported art: Aseprite files, 4bpp and 8bpp, animations, scrolling backgrounds |
| [`screens`](examples/screens) | A scene per screen: swapping and moving them |
| [`cube`](examples/cube) | 3D: a camera, the built-in meshes as nodes, and raw geometry commands |
| [`node_tree`](examples/node_tree) | The smallest game: a node tree from a scene file |

## Making a game

Put the game folder next to this repository. It needs a `project.json`:

```json
{ "name": "mygame", "title": "My Game", "startScene": "level1" }
```

and a two-line Makefile:

```make
DUALITY := ../duality
include $(DUALITY)/duality.mk
```

Scripts go in `source/`, scenes in `scenes/*.scene.json`, and there is no `main()`. Copy
`build.cmd` and `run.cmd` from an example and fix the path to `tools/`.

## Documentation

The design, decisions and roadmap are in [docs/architecture.md](docs/architecture.md). Every
subsystem also has an interactive walkthrough page in [docs/](docs) (open them in a browser):

| | |
|---|---|
| [ds-video](docs/ds-video.html) | How the DS draws: engines, backgrounds, sprites, VRAM banks |
| [scenes](docs/scenes.html) | Scenes, instances, scripts, the per-screen layout |
| [art](docs/art.html) · [tilemaps](docs/tilemaps.html) · [text](docs/text.html) | Importing art, maps and fonts |
| [compositor](docs/compositor.html) · [transitions](docs/transitions.html) · [screen-plan](docs/screen-plan.html) | Layers, windows, line effects, fades, screen plans |
| [3d](docs/3d.html) | The 3D hardware and the bank recipes |
| [physics](docs/physics.html) · [sound](docs/sound.html) · [streaming](docs/streaming.html) · [save-data](docs/save-data.html) · [keyboard](docs/keyboard.html) | Gameplay systems |
| [pc-host](docs/pc-host.html) | How the PC host models the DS |
| [cpp-reference](docs/cpp-reference.html) | Every C++ feature the engine uses, explained |

## Status

duality is a personal project, built in small steps to learn the hardware. 2D is broadly complete,
3D is under active development ([plan](docs/3d-plan.md)), and APIs still change. It is tested on
melonDS, DeSmuME and a real DSi.

## License

duality is released under the [MIT License](LICENSE). It builds on BlocksDS, Maxmod, SDL3,
Dear ImGui and other open-source projects, and borrows ideas from Godot and Nitro Engine. See
[CREDITS.md](CREDITS.md) for the full list and their licences.
