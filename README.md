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
the parts I wanted directly on the DS hardware: a node tree loaded from
scene files, signals, tweens, and an editor. Scripts are C++ headers with `ready()` and `process()`.
The engine handles the two screens, VRAM banks, sprite memory and fixed-point maths. The same game
also builds for the PC, where a model of the DS's video hardware draws it, which makes debugging and
profiling easier.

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

A script, from `examples/platformer`:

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

## Features

### Scenes and scripts
- Node tree, scenes as JSON, instanced sub-scenes, groups, signals, tweens, node references set from the scene
- One script per C++ header (`DL_NODE`). The build registers it, and its `///` comments become the editor's tooltips.
- Input through named actions (`input.json`), including the touch screen and the microphone

### Two screens
- A scene per screen, or one world spanning both; scenes can be swapped and moved between screens at run time
- The engine picks the VRAM bank layout from the project's screen plan
- Transitions, fades, `modulate` and screen slides on either screen

### 2D
- `Sprite2D`, `AnimatedSprite2D`, `TileMapLayer`, `Parallax2D`, `Background2D`, `Camera2D`, `CanvasLayer`, `zIndex` and y-sorting
- Mode 7, windows, per-scanline (HBlank) effects, translucency and display capture
- Art imported from Aseprite and PNG files (4bpp and 8bpp, animations, large scrolling backgrounds)

### 3D (in progress)
- `Node3D`, `Camera3D`, `MeshInstance3D`, and fixed-point `Vector3`, `Basis`, `Transform3D`, `Quaternion`
- All seven DS texture formats, including 4x4-compressed textures
- VRAM layouts for 3D on one screen or both

### Gameplay
- `CharacterBody2D`, `StaticBody2D`, `Area2D`, `RayCast2D`, with collision layers
- GUI: `Label`s in proportional pixel fonts, buttons, sliders, progress bars, box containers, an on-screen `Keyboard`
- Sound and music through Maxmod, chip sounds, music streamed from the ROM, microphone input
- Save data from one `DL_SAVE` struct; the console's clock, battery, backlight and lid

### Tools
- PC host (SDL3): runs the game on the desktop through a model of the DS display and 3D engines. On the reference cube test its 3D output matches melonDS on 88 % of pixels, with exact colours.
- Resource monitor (F4 in the PC host): sprites, VRAM, palettes, memory pools, sound and frame time per screen
- Editor (Dear ImGui): canvas with the world and both DS screens, move/rotate/scale gizmos, scene tree, inspector, signals, undo, file browser, built-in docs, Play button
- gdb and UBSan on the PC; unit tests for the engine and the editor's core

### Constraints
- No heap allocation during gameplay; pools and bump allocators report when they run out
- Gameplay maths in fixed point (`fx12`), never `float`
- Per-scanline and per-sample code is timed on the DS, not the PC

## Quick start

duality builds on Windows with [MSYS2](https://www.msys2.org) at `C:\msys64`, the
[Wonderful toolchain](https://wonderful.asie.pl) and [BlocksDS](https://blocksds.skylyrac.net):

```sh
wf-pacman -S blocksds-toolchain
pacman -S mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-sdl3   # PC host and tests
pacman -S mingw-w64-ucrt-x86_64-clang                            # optional: editor reference docs
```

Then, from an example folder:

| Command                                | Does                                                             |
| -------------------------------------- | ---------------------------------------------------------------- |
| `build`                                | Build the ROM (`build clean`; `build pc` for the PC host)        |
| `run`                                  | Build and open in melonDS (`run desmume`, `run pc`)              |
| `tools\test.cmd`                       | Run the unit tests on the PC (from the repository root)          |
| `tools\editor.cmd examples\platformer` | Build and open the editor (Linux and macOS: `make -f editor.mk`) |

### Examples

| Example                             | Contents                                                                                             |
| ----------------------------------- | ---------------------------------------------------------------------------------------------------- |
| [`showcase`](examples/showcase)     | Hardware effects: mode 7, windows, line effects, translucency, display capture, both screens at once |
| [`catcher`](examples/catcher)       | A small game: spawning, signals, collision, text, sound                                              |
| [`platformer`](examples/platformer) | Tile maps, a `CharacterBody2D`, a camera                                                             |
| [`bricks`](examples/bricks)         | A physics test                                                                                       |
| [`gallery`](examples/gallery)       | Imported art: Aseprite files, 4bpp and 8bpp, animations, scrolling backgrounds                       |
| [`screens`](examples/screens)       | A scene per screen, swapped and moved                                                                |
| [`cube`](examples/cube)             | 3D: a camera, the built-in meshes as nodes, raw geometry commands                                    |
| [`node_tree`](examples/node_tree)   | The smallest game: a node tree from a scene file                                                     |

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

Scripts go in `source/` and scenes in `scenes/*.scene.json`; there is no `main()`. Copy `build.cmd`
and `run.cmd` from an example and fix the path to `tools/`.

## Documentation

The design, decisions and roadmap are in [docs/architecture.md](docs/architecture.md). Each
subsystem has an interactive page in [docs/](docs), to open in a browser:

| Page                                                                                                                                                           | Covers                                                      |
| -------------------------------------------------------------------------------------------------------------------------------------------------------------- | ----------------------------------------------------------- |
| [ds-video](docs/ds-video.html)                                                                                                                                 | How the DS draws: engines, backgrounds, sprites, VRAM banks |
| [scenes](docs/scenes.html)                                                                                                                                     | Scenes, instances, scripts, the per-screen layout           |
| [art](docs/art.html) · [tilemaps](docs/tilemaps.html) · [text](docs/text.html)                                                                                 | Importing art, maps and fonts                               |
| [compositor](docs/compositor.html) · [transitions](docs/transitions.html) · [screen-plan](docs/screen-plan.html)                                               | Layers, windows, line effects, fades, screen plans          |
| [3d](docs/3d.html)                                                                                                                                             | The 3D hardware and the VRAM layouts                        |
| [physics](docs/physics.html) · [sound](docs/sound.html) · [streaming](docs/streaming.html) · [save-data](docs/save-data.html) · [keyboard](docs/keyboard.html) | Gameplay systems                                            |
| [pc-host](docs/pc-host.html)                                                                                                                                   | How the PC host models the DS                               |
| [cpp-reference](docs/cpp-reference.html)                                                                                                                       | The C++ features the engine uses                            |

## Status

2D is mostly complete. 3D is in development ([plan](docs/3d-plan.md)), and APIs still change.
Tested on melonDS, DeSmuME and a DSi.

## AI disclosure

This codebase was largely vibe-coded using Claude Opus 5.5. I don't claim credit for it beyond generally guiding the architecture and reviewing very loosely; I have not looked at the code line by line.

My goal was to quickly get it to a state where I can write my own games by hand within this Godot-like interface. Most of my intervention went into making sure that all the hardware capabilities of the system were exposed to the user in a flexible manner. 

## License

MIT; see [LICENSE](LICENSE). Third-party code, projects that served as references, and asset
credits are listed in [CREDITS.md](CREDITS.md).
