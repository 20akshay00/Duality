# duality

A small, Godot-shaped 2D engine for the Nintendo DS (node tree, scenes, `ready()` / `process()`),
built step by step as a learning project. The owner wants to understand the hardware and take part
in architecture decisions: present real decisions with a recommendation, explain new concepts where
they first appear in code, and build in small, runnable steps.

**Read [docs/architecture.md](docs/architecture.md) before changing the design**, and update it in
the same change when a decision changes. It holds the layout, the decisions table and the roadmap.

## Commands (Windows, from the repo or a project folder)

| What | Command |
|---|---|
| Build an example / game | `build` in its folder (e.g. `examples\node_tree\build.cmd`); `build clean`; `build registry` writes only `build/registry.json` and `docs.json` (the editor runs it when a game source file is saved, and on opening a project whose registry is older than the editor, i.e. the engine). Engine objects are shared by all games in `duality/build/engine/` (`build clean-engine`); after an engine change, one DS + one PC build and the tests are enough |
| Build and run in melonDS | `run` in its folder; `run level3` starts in another scene; `run desmume` for DeSmuME. Saves need melonDS's DLDI SD image enabled (docs/save-data.html) |
| PC host (SDL window) | `build pc` / `run pc` (`run pc level3`); exe in `build/pc/`. Saving a scene file reloads it; F5 restarts the scene; F2 shows collision shapes; F3 closes / opens the lid; F6 pauses / resumes, F7 steps one frame; `--shapes --paused --monitor --scale N --mute` (`platform/pc/host_options.h`, what the editor's Play options pass); F4 (or Play's "Resource monitor" option) opens the resource monitor (sprites, VRAM, palettes, memory, sound, the console's microphone / battery / backlight, time per stage, with highest values; `platform/pc/monitor/`, Dear ImGui) |
| Debug the PC host | Open the `duality` folder in VS Code, F5 (`.vscode/launch.json`): builds `build pc DEBUG=1` (-O0) and runs gdb; stops at breakpoints, `core::panic`, crashes and UBSan traps |
| Log a line | `debug::log("x %d", x)`: the PC host's terminal; on the DS, melonDS's log (in the terminal `run` was started from) |
| Measure code | `platform::ticks()` before and after, `platform::ticksToMicros(difference)`; show with `debug::printAt` |
| Run-time unit tests (PC) | `tools\test.cmd` (incremental, via `tools/test.mk`; includes `editor/document` and the editor's other plain-C++ parts) |
| The editor | `tools\editor.cmd [GAME_FOLDER]` (builds `editor.mk` into `build/editor/`, then runs it); `tools\editor.cmd build` builds only. Layers: `editor/` is above everything, nothing depends on it; `editor/document` is plain C++ with tests (`tests/editor/`), panels and the canvas change scenes only through commands. The canvas (`editor/canvas/`) shows the active scene in the real engine (editor mode, `preview_platform.cpp` as its platform layer; per-type drawing and handles, such as collision shapes, are gizmos in `editor/canvas/gizmos/`); the editor's icons are 16x16 PNGs in `editor/icons/` (README there), read at start-up; the game folder is the FileSystem panel (`editor/panels/file_system_panel`; drag assets onto the canvas, the tree or the inspector; files dropped from Explorer are copied in by `editor/project/file_import`); project.json and input.json are edited in Project > Project settings (`editor/panels/project_settings_window`); the Docs panel (F1) and the tooltips show the `///` docs; configuration warnings are a PC-side rules table (`duality/tools/configuration_warnings`), shown in the tree, the inspector and Problems; signals are connected in the Signals panel (`editor/panels/signals_panel`, beside the Inspector); Play (F5, F6 this scene, F8 stop) builds and runs the game on the PC host or in melonDS, its output in Output, its errors in Problems (click: the file at the line); Project > Export ROM (`editor/project/game_runner`); scripts are game classes in one header: Attach script writes `source/NAME.h` from `editor/project/script_template`, and source files open in an external code editor (`editor/app/code_editor`, VS Code by default); the game's art, fonts and maps are converted at run time (`editor/project/project_assets`), never by building the game; the editor's own node flags (`"editable"`, `"locked"`, `"grouped"`: `editor/document/canvas_flags`) sit on the node's entry in the scene file, checked by the converter and ignored by the game. Known limitations and unbuilt v1 features: docs/architecture.md, "The editor's known limitations" (keep it current) |

The DS toolchain is BlocksDS via MSYS2 + Wonderful at `C:\msys64`; `tools/build.cmd` sets the
environment. All PC-side code (tests, the scene converter, later the PC host) uses MSYS2's UCRT64
GCC 16, with gdb, pkg-config and SDL3 from `pacman` (`mingw-w64-ucrt-x86_64-{gcc,gdb,pkgconf,sdl3}`);
the `.cmd` wrappers set up that environment. Don't call a bare `g++` from another shell: an old
GCC 9 (`C:\MinGW`) may come first on PATH. Linux/macOS: system g++/clang and packages (GCC 15+ or Clang 19+: the PC host uses `#embed`). Emulators live next to the repo: `..\melonDS.exe`, `..\DeSmuME.exe`.

## Rules

- **Top-level folders are layers, subfolders are roles** (docs/architecture.md, "Layers"):
  core -> platform -> render / audio / save -> nodes -> game. `core/` (`math/`, `memory/`, `input/`)
  uses nothing else; `render/`, `audio/` and `save/` know no nodes; `nodes/` is everything built on Node:
  `object/` (Node, registry, signals), `tree/` (SceneTree and its passes, tweens, transitions),
  `io/` (scene files), node types in `2d/`, `audio/`, `gui/`. Tests mirror the folders.
  General-purpose maths goes in `core/math/`, never in the file that first needs it.
- **No libnds outside `duality/platform/nds/`.** `core/` and `nodes/` must compile on the PC; the
  test build enforces this. `core/math/intrinsics.h` is the single `#if defined(__NDS__)` switch.
- **DMA from CPU-written memory needs `DC_FlushRange` first** (melonDS doesn't emulate the cache,
  so this bug only appears on hardware). DMA can't read DTCM, where the stack is: build data for
  VRAM in static or main-RAM buffers (`copyToVram` falls back to a CPU copy). Never write VRAM 8
  bits at a time.
- **No heap allocation during gameplay**; bump allocators and pools, with clear panics when full.
- **Measure on the DS, not the PC.** The PC host's timings say nothing about 67 MHz: melonDS (DS mode) logs
  dropped frames, and `app::showFrameTimes(true)` shows the DS's own stage times (`duality/frame_watch.h`).
  Code run per line or per sample (192 lines x 2 screens a frame) is `DL_HOT` (ITCM, ARM code) and does its
  per-frame work once (`LayerEffect::beginLines`). A hybrid game is timed in DS mode: a DSi runs it at twice the speed.
- **All gameplay maths in fixed point** (`fx12`), never `float`: it's fast on the DS and makes PC
  tests bit-exact predictions of DS behaviour.
- **The PC host and the tests compile with UBSan (trap mode)**: undefined behaviour (signed overflow,
  shifts >= width, out-of-range array index) stops the program. Use unsigned types or masks when
  wrapping is intended.
- **Engine classes use `engineEnterTree` / `engineExitTree` / `engineProcess`**, not
  `onEnterTree` / `onExitTree` / `process` (those are the game's, and game code needn't call the
  base class).
- **Tooling must not cost the DS space or time.** Data only the PC tools need (the resource
  monitor, later the editor) lives on the PC side: the engine writes into a record the PC host
  hands it (`Renderer::recordOwners`), or the PC platform layer records it (`EffectLog`).
  Read-only accessors are fine (inline, or dropped by `--gc-sections`).
- New engine logic gets tests in `tests/` (run-time) or `duality/core/tests.cpp` (compile-time).
- **Every registered type, property, signal, method and enum value has a `///` doc** on its
  declaration (for an accessor, on its getter): first sentence the summary, then units and range
  (`duality/tools/doc_extractor.h`). Inspector hints are tags in the same block (`/// @range 0 90`,
  `@flags layers`, `@group Floor`, `@multiline`, `@showIf shape Capsule`), never registry data: they cost the DS nothing. A test fails on an undocumented engine member; dlscene writes
  them to `build/docs.json` for the editor.
- Every C++ feature used in the code has an entry in [docs/cpp-reference.html](docs/cpp-reference.html)
  (the `ENTRIES` list); add one when introducing a new feature.
- Engine macros use the `DL_` prefix; includes are written `"duality/..."`.
- Never claim a visual result without checking it in melonDS (a window screenshot works).
- **Complex hardware or architecture gets a visual walkthrough** in `docs/` (a self-contained,
  interactive HTML page, like [docs/ds-video.html](docs/ds-video.html)): what the hardware does,
  how the engine abstracts it, which layer owns what, and a small simulation where it helps.
  Link it from the relevant section of architecture.md and keep it in sync when the design changes.
- **Games are node types + textures + `scenes/*.scene.json`; no `main()`** (the engine's runs
  `START_SCENE`). **A game's node type (a script) is one header in `source/`**, class with
  `DL_NODE`, code inside the class, globals `inline`: the build writes its `DL_TYPE`
  (`dlscript`, `duality/tools/script_scanner.h`; public fields are properties). Don't write
  `DL_TYPE` in game code; engine types keep hand-written ones (docs/scenes.html, "Scripts").
  Node names in scenes are PascalCase, as in Godot. A game's settings (name, title, start scene, icon, `console`: DS (runs on both) or DSi (DSi only, 16 MB;
  `os::isDSi()`), collision layer names) are in
  its `project.json`; its Makefile is `DUALITY := ...` + the include (`dlproject` makes
  `build/project.mk`). Scene files have one canonical layout, comments kept: `dlscene --format`
  (`duality/tools/scene_file.h`). The build compiles a per-game converter (`build/host/dlscene.exe`) with the PC
  compiler, so game code must compile for the PC too. `duality/tools/` and `tools/dlscene/` are
  PC-only and never part of a ROM.
- **Art is files under `art/`** (`.aseprite`, `.ase`, `.png`, any subfolder), converted at build
  time; a texture's name is its path there without the extension (`"characters/robot"`).
  Art larger than 64x64 is a background texture, shown by a `Background2D` on an image layer
  (BG2/BG3). Per-image options (progress-bar frames, palette `cycles`) are `art/NAME.import.json`. Procedural textures (`Texture::procedural`) are for generated shapes and tests.
  docs/art.html.
- **Maps are Tiled files under `maps/`** (`.tmj`, tile sets `.tsj` + PNG/Aseprite; JSON, CSV
  layers, fixed size): each map becomes a scene of its name with a `TileMapLayer` per layer
  (at most two: Back, Front), data named "MAP/LAYER", and its object layers' objects as
  nodes (a class naming a scene places an instance). Tile animations and tile properties
  (`cellTileData(cell).customString("kind")`) come from the tile set. docs/tilemaps.html.
- **A scene is Dual (both screens, one world; the default) or Single** (`"layout": "Single"`, one
  screen, its own world): two `SceneTree`s in a `SceneStage` (`nodes/tree/scene_stage.h`, docs/scenes.html
  section 10), one per 2D engine, sharing one scene-memory block from its two ends;
  `app::stage().changeScene(name, Screen::Bottom)`, `moveScene`, `swapScreens` (one register bit, no
  upload). A node's `tree()` is its screen's (`tree()->changeScene` replaces that scene); `app::stage()` is both.
  **`Engine` (Main, Sub) vs `Screen` (Top, Bottom):** everything below the stage (DisplayState, the
  renderer, the platform, VRAM, palettes, `screen::` effects, a Dual world's halves) is per engine;
  only `SceneStage`'s API, scene files' `"screen"` and the stylus speak of physical screens
  (`SceneStage::engineOn`). The `screens` node property (Top / Bottom / Both) names the engines' halves.
  A second start scene for the other screen: project.json's `startSceneOther`. The editor sets a scene's
  layout in the canvas toolbar (`SetSceneSettingsCommand`); "Beside:" previews another scene on the other screen.
- **A scene places another with `"instance": "name"`** (+ `props`, `overrides`, and a `"type"` derived from its root's for a script on it), resolved by
  the converter (docs/scenes.html, section 8); scenes and maps may instance each other.
- **Sounds are files under `sounds/`** (effects `.wav` / `.ogg`, music `.xm` / `.it` / `.s3m` /
  `.mod`, any subfolder), named by their path without the extension (`"fruit/catch"`), played
  with `audio::play` / `audio::playMusic`, or by an `AudioStreamPlayer` node (`stream`: a sound
  name) for sounds a game controls. Recordings (`.wav` / `.ogg` / `.mp3`) longer than 10 s are music streamed
  from the ROM's files (NitroFS, `build/nitrofs/`; `platform::openRomFile`; docs/streaming.html), per-file
  options in `sounds/NAME.import.json` (`stream`, `loopStart`, `rate`, `mono`). **Chip sounds** are effects made by
  the DS's tone / noise channels from numbers, `sounds/NAME.sfx.json` (`duality/tools/chip_sound_file.h`; the editor's
  Inspector edits them, sfxr-style: presets, Mutate, sliders), stepped once a frame by `audio/chip_voice.h` on
  channels 8-9 (square) and 14-15 (noise), taken from Maxmod at start-up (docs/sound.html, section 11). Maxmod on both platforms (headless in the PC host);
  `DUALITY_AUDIO_DUMP=file` makes the PC host write what it plays. docs/sound.html.
- **How a whole screen looks is a `ScreenEnvironment` node** (`nodes/2d/screen_environment.h`: brightness,
  fade, tint over every palette, mosaic, backdrop, echo), one per screen, applied every frame (tweenable);
  `screen::` calls are engine-internal (`render/screen_effects.h`), reset on every scene change; the DS applies
  them in hardware, the PC host's display emulator with the same formulas. **Mosaic per node** is
  `Node2D.mosaic` (inherited; one size per screen for sprites, one for layers: the largest). **Tint and translucency are `modulate`** (Node2D, Godot's: a Color
  with alpha, inherited; `selfModulate` not): a tint is a tinted copy of the palette (`render/palette_tints.h`,
  16 slots per kind per screen), the alpha is alpha blending, one level per screen (the frontmost's); sprites at another level become
  bitmap sprites with their own alpha (`render/bitmap_sprites.h`, 2 bytes a pixel of VRAM). **Slides** are transitions (`Transition::slide`): the renderer
  draws shifted (`ScreenLayout::shiftX / shiftY`), no uploads. docs/transitions.html.
- **The compositor** (docs/compositor.html): BG2/BG3 are rotation layers (Background2D and TileMapLayer
  turn and scale); per screen a line table (`LineState`, the registers BG1HOFS..BLDY, encoded by
  `display_state.h`'s functions; 12 or 17 words per line, plus a backdrop per line) copied by an HBlank DMA when
  anything varies per line, composed last by `Renderer::composeLines`; the PC host reads it back. Games use
  `ScreenWindow` (Rect / Ellipse / Sprites with `Sprite2D.asWindow`: what shows inside and outside), `repeat` on a
  Background2D / TileMapLayer (the picture repeats beyond its edges: endless scrolling, wave edges), line effects
  attached to what they change (`LayerEffect` under a Background2D / TileMapLayer / Label: `WaveEffect`,
  `PerspectiveEffect`; `ScreenEffect` under a ScreenEnvironment: `GradientEffect`; `RawLineEffect`: every register)
  and `ScreenEnvironment.echo` (display capture: trails; main engine only, its sprites in 64 KB). Showcase: `examples/showcase`.
- **The screen plan** (docs/screen-plan.html, `platform/screen_plan.h`): what BG0-BG3 are for per screen
  (Off / Debug on BG0, Off / Labels on BG1, Off / Image NAME / Bitmap NAME on BG2-BG3), from project.json's
  `"screenPlan"` or a scene file's own (the converter bakes it into every scene), or `setScreenPlan` mid-scene
  under a transition (`render/screen_plan_change.h` re-uploads). `layoutVram` places everything in the 128 KB;
  Background2D / TileMapLayer / Keyboard name their `layer` (`@screenLayer` hint: the editor lists the plan's).
- **Menus are `Control` / `Button` nodes** (`nodes/gui/`): a Label child for the text, a child named
  `Focus` shown while focused; `HSlider` / `VSlider` (a `Range`) move a child named `Grabber`; `TextureButton` draws its
  states from one texture's frames; `TextureProgressBar` shows the frame for its value (the levels cut
  from one image by `art/NAME.import.json` `{ "progressFrames": 17 }`); `HBoxContainer` / `VBoxContainer`
  lay out their child Controls (`queueSort()` after changing a child's size in code); connect `pressed` in the scene file. Game input goes through actions
  (`input::pressed("jump")`, the game's `input.json`; built-in `ui_*`), not raw buttons. **The microphone is input**:
  `input::micLevel()` and a `Mic` button for actions (`"blow": ["Mic", "X"]`), powered only while used; recording it is
  `audio::startRecording` into a game-owned `RecordingBuffer` (`audio/recording.h`). PC host: M is a blow.
- **Text entry is the `Keyboard` node** (`nodes/gui/keyboard.h`, docs/keyboard.html): one generated
  image on the bottom screen (drawn with its scene's engine), not libnds's keyboard.
- **The console is `os::`** (`platform/os.h`): clock, the owner's name / language / colour,
  `setSleepOnLid`, `battery()`, `setBacklight()`. The lid is the engine's: nodes get `onPaused()` / `onResumed()`, and the
  engine sleeps between frames (never call libnds's sleep functions).
- **Solid things are physics bodies** (`nodes/2d/physics_body2d.h`, `static_body2d.h`,
  `character_body2d.h`; docs/physics.html):
  `StaticBody2D` for walls, `CharacterBody2D` moved with `moveAndCollide` / `moveAndSlide`
  (velocity in pixels per frame); `Area2D` only detects. Queries (raycasts) go through
  `tree()->physics()` or a `RayCast2D`. Our own fixed-point code, no physics engine. Shapes
  are convex (circle, rect, capsule, polygon, rotation applies) or a world boundary; `oneWay`
  for platforms. TileMapLayers collide through their tile set's shapes (from Tiled).
- **Save data is a `DL_SAVE` struct** (`save/save.h`, docs/save-data.html): a global, loaded once at
  start-up, stored at quiet moments (it blocks); results, never panics, when there's no SD card.
- **Animate with tweens** (`nodes/tree/tween.h`, Godot's API: `createTween().tweenProperty(node,
  "position", value, frames)`), not hand-written counters in `process()`.
- **Draw order is `zIndex`** on any `Node2D` (relative to the parent), plus `ySortEnabled` for
  top-down scenes; z against the two image layers' z puts a sprite in front of, between or
  behind them. **Scrolling is a `Camera2D`** (screens Both / Top / Bottom); HUDs and GUI go in a
  `CanvasLayer`; Labels never scroll. docs/tilemaps.html.
- **Text in games is `Label` nodes** (BG1, fonts from `fonts/NAME.font.json`); `debug::printAt` is
  for development overlays only.
- Third-party code goes in `third_party/<name>/` with its licence and a README (version, source,
  hash), and is credited in the README's "License and credits".
