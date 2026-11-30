# duality

A small 2D engine for the Nintendo DS, shaped like Godot: a node tree, scenes, `ready()` / `process()`,
with the DS hardware (two screens, OAM, VRAM banks, fixed-point maths) handled by the engine.

Work in progress, built step by step. Design and decisions: [docs/architecture.md](docs/architecture.md).
Every C++ feature used, explained: [docs/cpp-reference.html](docs/cpp-reference.html).

## Building (Windows, native)

Requires MSYS2 at `C:\msys64` with the Wonderful toolchain and BlocksDS
(`wf-pacman -S blocksds-toolchain`). The editor's reference docs (`build/docs.json`, written by
`tools/dldoc`) need libclang: `pacman -S mingw-w64-ucrt-x86_64-clang`; without it a build skips
them. Then, inside a project folder:

```
build            build the ROM
build clean      remove build output
run              build and open in melonDS (run desmume: DeSmuME)
```

Try it with `examples/node_tree` (a node tree from a scene file), `examples/catcher` (a small game: spawning, signals, collision, text, sound) `examples/gallery` (imported art: Aseprite files, 4bpp and 8bpp, animations, scrolling background images) `examples/screens` (a scene per screen: swapping and moving them), `examples/cube` (3D: a camera and the built-in meshes as nodes, and a cube by raw geometry commands; drawn on the DS so far) or `examples/showcase` (Hinge: mode 7, windows, line programs, translucency, display capture and both screens together). Unit tests run on the PC with `tools\test.cmd` (needs a C++20
PC compiler: on Windows MSYS2's `mingw-w64-ucrt-x86_64-gcc`; override with `HOST_CXX`).

## Using it in a game

Put the game next to this repository, with its settings in `project.json`:

```json
{ "name": "mygame", "title": "My Game", "startScene": "level1" }
```

and a two-line Makefile:

```make
DUALITY := ../duality
include $(DUALITY)/duality.mk
```

Game code goes in `source/`. Copy `build.cmd` / `run.cmd` from an example and adjust the path to
`tools/`.

## The editor

`tools\editor.cmd examples\platformer` builds and opens the editor (in progress: a canvas
with the world and both DS screens, move / rotate / scale, scene tree, inspector, undo, save;
docs/editor-plan.md). On Linux and macOS: `make -f editor.mk`.

## License and credits

duality is released under the [MIT License](LICENSE).

It builds on these projects (third-party code is kept in `third_party/<name>/` together with its
own license file):

| Project | Used for | License |
|---|---|---|
| [BlocksDS](https://github.com/blocksds/sdk) and its libnds | DS toolchain, hardware library | zlib / MIT-style (see each component) |
| [SDL3](https://libsdl.org) | The PC host's window, input and timer; from the system's packages (MSYS2 `mingw-w64-ucrt-x86_64-sdl3`, `libsdl3-dev`, `brew install sdl3`), not in this repository | zlib |
| [font8x8](https://github.com/dhepper/font8x8) by Daniel Hepper (after IBM's VGA font, via Marcel Sondaar) | Debug text (`debug::printAt`) on the DS and PC, and the PC host's overlays; `third_party/font8x8/` | Public domain |
| [Ark Pixel](https://github.com/TakWolf/ark-pixel-font) by TakWolf | The default Label fonts (BDF files read at build time); `third_party/ark-pixel-font/` | SIL Open Font License 1.1 |
| [cute_aseprite](https://github.com/RandyGaul/cute_headers) by Randy Gaul | Reading Aseprite files in the art converter; PC tools only, never in the ROM. v1.04, `third_party/cute_aseprite/` | zlib or public domain |
| [LodePNG](https://github.com/lvandeve/lodepng) by Lode Vandevenne | Reading PNG images in the art converter; PC tools only. 20261102, `third_party/lodepng/` | zlib |
| [ptexconv](https://github.com/Garhoogin/ptexconv) by Garhoogin | Reducing colours and encoding 4x4-compressed textures in the 3D texture converter; PC tools only, never in the ROM. 1.7.2.0 (texture conversion core only), `third_party/ptexconv/` | BSD 2-Clause |
| [nlohmann/json](https://github.com/nlohmann/json) by Niels Lohmann | Reading scene files in the converter (later also the editor); PC tools only, never in the ROM. v3.11.3, `third_party/nlohmann/` | MIT |
| [Maxmod](https://github.com/blocksds/maxmod) by Mukunda Johnson, Antonio Niño Díaz and contributors | Sound and music: on the DS BlocksDS' `libmm9` and ARM7 program; in the PC host its headless player, compiled from `third_party/maxmod/` (v1.25.0) | ISC |
| [stb_vorbis](https://github.com/nothings/stb) by Sean Barrett | Decoding OGG effects in the sound converter; PC tools only. v1.25, `third_party/stb_vorbis/` | MIT or public domain |
| [dr_wav](https://github.com/mackron/dr_libs) by David Reid | Reading and writing WAV files in the sound converter; PC tools only. v0.14.7, `third_party/dr_wav/` | Public domain or MIT-0 |
| [dr_mp3](https://github.com/mackron/dr_libs) by David Reid (core from minimp3 by lieff) | Reading MP3 files in the sound converter; PC tools only. v0.7.5, `third_party/dr_mp3/` | Public domain or MIT-0 |
| [Dear ImGui](https://github.com/ocornut/imgui) by Omar Cornut and contributors | The PC host's resource monitor (F4), later the editor; PC only. v1.93.0 (docking), `third_party/imgui/` | MIT |
| [IBM Plex](https://github.com/IBM/plex) Sans and Mono by IBM | The tools' interface type (resource monitor, editor); PC only. Sans 1.1.0, Mono 2.5.0, `third_party/ibm-plex/` | SIL Open Font License 1.1 |

Sounds in the examples and tests (CC0, credited although not required): effects and jingles by
[Kenney](https://kenney.nl) ("Digital Audio", "Music Jingles", "Interface Sounds"); "Dark 8bit song"
by sauer2 ([OpenGameArt](https://opengameart.org/content/dark-8bit-song)). The walkthrough
`docs/sound.html` embeds five of Kenney's sounds. See `examples/catcher/sounds/README.md`.
