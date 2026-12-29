# Roadmap

Moved out of docs/archive/architecture.md on 2026-12-22. The finished steps' table is history; the
feature catalogue and *TODO: not yet designed* are kept current.


| Step | Delivers | Done when |
|---|---|---|
| 1a | `Vector2`, `Transform2D`, asserts, `BumpAllocator` | Compile-time tests pass; running out of memory shows the crash screen |
| 1b | `Node` / `Node2D` / `Sprite2D`, `SceneTree`; scenes written in C++ | Demo as a node tree: a parent sprite with a child orbiting it, on both screens |
| 1b+ | Run-time tests on the PC, hardware-free `core/` (own trig table, `intrinsics.h`), `CLAUDE.md` | `tools\test.cmd` passes; the PC build fails if `core/` or `scene/` includes libnds |
| 1c | `platform/nds`, renderer, `DisplayState`, textures | No hand-written OAM in the demo; matrix sharing and auto double size visible on the overlay. Done: 10 sprites share 2 matrices, engine ~5% of a frame |
| 1d | Registry, properties, binary scenes, converter, `START_SCENE` | Demo scene loaded from JSON. Done: the node_tree demo is a scene file; 66 PC tests |
| 2 | PC host | Same demo in an SDL window; editing the JSON reloads it live. 2a done: `build pc` / `run pc` show the demo like melonDS. 2b done: saving a scene file reloads it; errors shown over the game; F5 restarts the scene. 2c done: VS Code F5 debugs the PC host with gdb (`build pc DEBUG=1`); UBSan (trap mode) in every PC build and the tests |
| 4a | `Random` (PCG32), `queueFree`, `ScenePool` (scene files instanced into slots in scene memory), `Scene` property type | Tests; instances spawned and freed on DS and PC. Done: `examples/fruit_basket` spawns falling fruit; 65 µs per 2-node spawn on the DS (melonDS), 216 B per slot; 86 PC tests |
| 4b | Signals: `Signal<Args...>`, connection pool, lifetime, `DL_SIGNAL` / `DL_METHOD`, `"connections"` in scene files | Tests, including disconnection when either end is destroyed. Done: Catcher counts `missed` fruit through a signal; 97 PC tests |
| 4c | `CollisionObject2D` + `Area2D` (circle / axis-aligned rect, layer / mask), overlap pass emitting `areaEntered` / `areaExited`, outlines on the PC | Tests on overlap maths and enter/exit order. Done: Catcher's fruit and paddle are areas, catches counted on DS and PC, F2 shows shapes; 106 PC tests |
| 4d | `examples/fruit_basket`, the first game | Playable in melonDS and the PC host. Done: 3 lives, game over, Start/tap restarts (scene change), best score kept across restarts, difficulty rises every 5 catches, Select shows engine statistics |
| 5a | Background layers in `DisplayState` and the PC host; font tiles; debug text on the engine's own BG0 (libnds console removed) | Debug text looks the same on DS and PC; PC pixel tests of the layer. Done: both examples on DS and PC, text in front of sprites; 110 PC tests |
| 5b | Fonts from BDF (styles baked in), `Label` drawing into tile strips, `String` / `Color` property types, palette and tile accounting | Tests on BDF parsing, baked styles, alignment, strips and the map, palette and tile counts. Done: node_tree shows three labels on DS and PC; 122 PC tests |
| 5c | Catcher's score, lives and game over as Labels | Outlined variable-width HUD on DS and PC; strip redraw and map build measured. Done: 99 µs/frame for 7 labels, ~150 µs per redraw |
| 6a | Art converter (Aseprite + PNG, recursive `ARTDIR`, path names), 4bpp/8bpp, extended palettes, palette slots, PC host support | Tests on conversion (flattening, alpha, palettes, padding, tiles) and slot counting; an example with the owner's sprites, 4bpp and 8bpp, on DS and PC. Done: `examples/imported_art`; 144 PC tests |
| 6b | Frames and animations (tags or layers), `Sprite2D.frame`, `AnimatedSprite2D` | The robot's Idle / Walk / Jump play on DS and PC; tests on duration conversion and the per-file rules. Done: gallery robot; 151 PC tests |
| 6c | Screen-sized images on BG2/BG3 | A 256×192 background from an `.aseprite` file behind the sprites. Done: `Background2D`, any size (distinct tiles ≤ 1023), clipped and scrolled; gallery on DS and PC; 163 PC tests |
| 7a | Maxmod on DS (ARM7 core, `libmm9`) and headless on PC (SDL3); `sounds/` with WAV and modules through `mmutil`; the bank in the ROM; `audio::play`, `playMusic` / `stopMusic` with fades | Catcher plays music and a catch sound in melonDS and the PC host. Done: Catcher's music, catch, miss and game-over jingle; OGG decoding and resampling came forward from 7b (all test sounds are OGG); 171 PC tests |
| 7b | MP3 decoding; per-file checks and messages (OGG, mono and resampling done in 7a) | An MP3 effect plays; tests |
| 7c | `AudioStreamPlayer` (properties incl. `fade`, `jingle`; `finished`; stops on leaving the tree); `Sound` property type; jingles with ducking | Catcher's music and game-over jingle are nodes in its scene files. Done: 177 PC tests |
| 8a | `ScreenEffects` in `DisplayState` (brightness, colour effect, mosaic); DS registers; PC display emulator; `screen::` API | Pixel tests per stage; Catcher dims its playfield at game over. Done: 183 PC tests |
| 8b | `changeScene(name, Transition)`: fade (black/white) and mosaic; input muted during "out", music faded; repeated requests | Tests on phases and timing; Catcher's restart fades on DS and PC. Done: 191 PC tests |
| 8c | Iris and wipe: cover tables, HBlank DMA, the window rules in the PC host | An iris sequence in melonDS matches the PC host. Done: centre within a line; 196 PC tests |
| 8d | Tweens (Godot's API): owners and targets, pools, property / interval / callback / method steps, `Trans` and `Ease`, `parallel`, `setLoops`, `finished` | Tests on curve values, step order, a freed target, a freed owner. Done: 204 PC tests |
| 8e | Input actions (`ui_*`, `input.json`); `Control` (focus, touch) and `Button`; Catcher's title and credits scenes | Title -> game with an iris on Play, on DS and PC. Done: 218 PC tests |
| 9a | Save data: `DL_SAVE` struct, record format with CRC-32, version rules, tmp/rename/backup sequence, PC backend | Tests on round trips, changed structs, a power cut after every step, corrupt files; a PC save loads. Done: 227 PC tests |
| 9b | DS/DSi backend (`fatInitDefault`, `/data/NAME/`), no-storage path; Catcher's best score on its title | Best score survives a restart on PC, melonDS and a DSi; runs without an SD card. Done in melonDS (DLDI) and PC; DSi hardware to check |
| 10a | On-screen keyboard: generated default, `Keyboard` node, Catcher's name entry | Typing by tap and d-pad on DS and PC. Done: 236 PC tests |
| 11 | The console: `os::` clock and settings, lid (onLidClosed / onLidOpened, the engine sleeps), `debug::log` | Done: 242 PC tests; F3 lid in the PC host; log and firmware name in melonDS. Sleep on a DSi still to try |
| 12 | Physics bodies: sweep primitive, `PhysicsServer` queries, `StaticBody2D` / `CharacterBody2D` / `RayCast2D`, Bricks | Done: 257 PC tests; Bricks on PC and in melonDS |
| 13a | `zIndex` (relative), `ySortEnabled` / `ySortOrigin`, z to hardware priority | A sprite between two layers on DS and PC; sort tests. Done |
| 13b | `Camera2D` (Both / Top / Bottom, follow, limits, smoothing, margins, offset), `CanvasLayer`, `Parallax2D` | A scrolling test scene on both screens. Done: gallery `camera` scene; 270 PC tests |
| 13c | Tiled converter (maps to scenes), `TileMapLayer` drawing, flips, animated tiles, objects, tile queries; scene instances | A Tiled map larger than the screen, scrolled, on DS and PC. Done: layers, converter, scene instancing, objects, tile animations and custom data |
| 13d | Convex polygon sweeps (slopes, rotated rectangles), tile collision by grid walk, one-way, stop on slope | Hand-worked tests; walking slopes and one-way platforms. Done |
| 13e | A platformer (Tiled levels, CC0 tiles) | Played on DS and PC |
| 3a'' | Reference docs: `///` on every registered engine type and member, extracted into docs.json by dlscene | Done: 334 PC tests; a test fails on an undocumented engine member |
| 3c | The canvas: world view and screens view (the engine's renderer), select, move, rotate, scale, snapping, nudging; a game's art, fonts and maps loaded at run time; edits inside instances as overrides | Done: 332 PC tests; a coin moved on the canvas shows in the game |
| 3b | The editor program: window, docking, project and scene open / save (unchanged scenes untouched), undo, command palette, focus | Done: 319 PC tests; saving the platformer unchanged leaves it byte for byte |
| 3a | Engine work for the editor: Marker2D, point-list properties (polygons in scene files), canonical scene files with comments (`dlscene --format`), `project.json`, runtime textures, the converter's and tree's editor mode | Done: 314 PC tests; examples moved to `project.json` |
| 3a' | The PC host's resource monitor (F4): Dear ImGui and IBM Plex vendored, frame-stage timing, OAM owner records, a PC-side effect log | F4 in the platformer shows every counter with highest values. Done: 301 PC tests; nothing added to the DS build but the frame-stage times |
| 10b | Custom keyboard art (Aseprite tags and slices), PC keyboard typing | A custom keyboard from a test `.aseprite`; tests on the rules |
| 3 | Editor (after phase 4, decided 2026-11-23: a real game first shows what the editor must support) | Visual node placement and editing; both Play buttons work |
| later | Code hot reload (game code as a shared library in the PC host), `Camera2D`, tilemaps, 4bpp, scene instancing, handles | As needed |

### Feature catalogue: what the DS and DSi offer (2026-11-25)

Taken from the BlocksDS tutorials (basic, intermediate, advanced:
https://blocksds.skylyrac.net/tutorial/), to see what duality exposes and what it could. Target:
the DSi (its own SD slot, 16 MB RAM); DS-only hardware (the GBA slot) is left out. Each "next" or
"later" row still needs its own design discussion.

| Area | Feature (BlocksDS API) | In duality | Recommendation |
|---|---|---|---|
| Input | Buttons, touch (`scanKeys`, `touchRead`) | Done: `input::`, actions, `Control` | — |
| Input | Lid (`KEY_LID`; libnds sleeps a few frames after closing) | 11: `onLidClosed` / `onLidOpened`, `input::lidClosed` | Built: the engine sleeps between frames (`os::setSleepOnLid`) |
| Input | Microphone (`soundMicRecord`; 12-bit DS, 16-bit DSi) | Built 2026-11-29 (phase 18): `input::micLevel`, the `Mic` button in actions, `audio::` recordings | Pitch detection; 12-bit samples |
| Input | DSi power button (libnds' ARM7 `i2cIRQHandler`; default: reset at once, off when held) | C2: every node's `onPowerButton()`, in DSi builds | Built 2026-12-22 (site/internals/frame.md, "The DSi's power button"); a debug build's tap seen on a DSi |
| Input | Software keyboard (`keyboardDemoInit`, BG3 of the sub screen) | 10a: `Keyboard` | **Built (10a; 10b: custom art): our own `Keyboard` node**, [docs/learning/keyboard.html](learning/keyboard.html): one background image (keys on the tile grid; pages as maps; highlight as a palette swap), a default generated at run time, custom art as Aseprite with a slice per key. Same cost as libnds's, PC host too, a `Control` |
| System | Clock (`time()`, `localtime`; RTC on the ARM7) | 11: `os::now()` | Built |
| System | Firmware settings (`readUserSettings`: name, birthday, language, favourite colour) | 11: `os::userName()` etc. | Built (Catcher's default name) |
| System | Battery level (`getBatteryLevel`; DSi 15 levels), backlight (`systemSetBacklightLevel`) | Built 2026-11-29 (phase 18): `os::battery`, `os::setBacklight` | A battery icon node, if a game wants one |
| System | DSi's 16 MB RAM and 134 MHz CPU (`isDSiMode`, `setCpuClock`, `*.twl*` sections) | Built 2026-11-28: project.json `"console": "DSi"`, `os::isDSi()` (phase 15) | Larger default pools for DSi games, if games want them |
| Video 2D | Sprites (4/8bpp, affine, double size, extended palettes) | Done | — |
| Video 2D | Tiled and image backgrounds, extended palettes | Done (BG1 text, BG2/3 images) | — |
| Video 2D | Affine backgrounds: rotate / scale a layer (`bgRotate`, `bgSetScale`) | Built 2026-11-28: display mode 5, the image layers are extended rotation layers; Background2D / TileMapLayer turn and scale with their node | Per-line: line programs (docs/learning/compositor.html) |
| Video 2D | Large maps: scrolling past 512x512 by streaming the map | Built 2026-12-19 | F8a: the hardware map as a ring; F8b: layers past 64 cells read from the card in 2 KB chunks ("Phase 13") |
| Video 2D | Brightness, colour effects, windows, mosaic, HBlank DMA | Done (phase 8); windows and per-line registers for games 2026-11-28 (the compositor) | — |
| Video 2D | Alpha blending of sprites and layers (`BLDALPHA`, `SpriteMode_Blended`) | Built 2026-11-28: `modulate`'s alpha (Node2D, inherited; it replaced `opacity`) on Sprite2D, Background2D, TileMapLayer; its colour tints through palette copies | One level per screen (the frontmost's); layers opaque while a dim is on; Labels not translucent (docs/learning/transitions.html, section 6) |
| Video 2D | Object window (sprite-shaped window: spotlights, masks) | Built 2026-11-28: `Sprite2D.asWindow`, `ScreenWindow` shape Sprites | — |
| Video 3D | The 3D engine (main screen; 2048 triangles / frame; lights, fog, toon, outlines) | No | Later, its own phase: e.g. a 3D layer behind 2D, or GL2D for more than 128 sprites |
| Video 3D | Video capture, render to texture, motion blur, dual-screen 3D at 30 fps | The echo (motion blur, 2D) built 2026-11-28: `ScreenEnvironment.echo` (bank A lent, main sprites in bank E) | One picture across both screens, render to texture: not built (no free bank the sub engine can read) |
| Sound | Maxmod: modules, effects, jingles | Done (phase 7) | — |
| Sound | PSG square and noise channels (`soundPlayPSG`) | Built 2026-11-29 (phase 17): chip sounds, `sounds/NAME.sfx.json`, on channels 8-9 and 14-15 | Chip instruments in sequenced music (Furnace) |
| Sound | Streamed audio (Maxmod streams) | No | Later: long recordings, voice |
| Storage | SD card files (`fatInitDefault`, `sd:/`, `fat:/`) | 9a PC; 9b DS | Phase 9 |
| Storage | NitroFS: files inside the ROM, loaded on demand (`nitroFSInit`, `nitro:/`) | Built 2026-11-28 (phase 16): `build/nitrofs/` packed into the ROM, `platform::openRomFile`; streamed music uses it | Art, effects and modules loaded per scene from it; a file API for games |
| Network | Local wireless, DS to DS, up to 16 players (DSWiFi) | No | Later, its own phase (a big design: lockstep or host-authoritative) |
| Network | Internet Wi-Fi (DSi: WPA2), TLS (Mbed TLS, libcurl) | No | Not planned (leaderboards at most) |
| Camera | DSi cameras (`cameraInit`, 640x480, YUV) | No | Later, DSi only (TODO below) |
| Speed | ITCM / DTCM placement, ARM instead of Thumb for hot code (`ITCM_FUNC`, `ARM_CODE`), `cpuStartTiming` | Built 2026-11-29: `DL_HOT` (core/math/scalar/intrinsics.h) puts the line tables' loops, the built-in line effects and the music decoder in ITCM as ARM code; `DL_ARM_FILE` (2026-12-06) compiles a whole file as ARM in main RAM (the 3D collision casts, 1.5x faster than Thumb) | Label drawing's loops, if profiling asks |
| Debug | `fprintf(stderr)` to melonDS / no$gba (`consoleDebugInit`) | 11: `debug::log` | Built |

### TODO: not yet designed

- **Furnace music (deferred 2026-11-29).** Furnace (the chip tracker) models the DS: 16 sample
  channels, the last 8 switchable to PSG (6 pulse with duty, 2 noise), duty effect `12xy`, 8-/16-bit
  and IMA-ADPCM samples; its `.fur` format is documented (`papers/format.md` in its repository);
  VGM has no DS chip, and its "command stream" export leaves instrument macros to the player. Plan if
  taken up: F1 a build-time `.fur` reader (DS system only) into a compact song; F2 an ARM9 sequencer
  (rows, ticks, instruments with volume / arpeggio / duty / pitch macros) on the PSG and sample
  channels through `audio::playMusic`, reusing chip sounds' stepping; F3 the common effects, with
  warnings for the rest; F4 a check against Furnace's own WAV export. Open: effects taking a song's
  channel while they play (NES-style, recommended) vs channels reserved for effects. XM through Maxmod
  covers music meanwhile (chip timbres as tiny looped square samples).

- **A release that installs and builds less (open 2026-12-21).** A new user of the full zip waits for
  the toolchain's install (Linux, macOS) and for a first engine build, and needs a PC compiler even for
  a DS-only game. Two choices cause most of it, each open for the owner:
  - A. The converter links the game's scripts to learn its node types, so every ROM build compiles it
    with a PC compiler. It could read the types from dlscript's scanner instead, which already reads
    every script header as text. The converter would then be one prebuilt program in the zip, and a
    ROM build would need only the bundled DS toolchain. Cost: the scanner can't evaluate a default such
    as `Vector2{3, 4} * 2`, so scripts would need defaults it can read, or the converter would stop
    relying on them.
  - B. Engine limits are `-DDL_...` flags that change engine classes' sizes, so a game with its own
    limits gets its own engine copy. The engine could read them at start-up and carve its pools from
    one block reserved at boot. Cost: no compile-time array sizes, and running out of DS memory shows
    at boot, not at link time.

  Three pieces for docs/toolchain-plan.md wait on A: a toolchain that works wherever it is unzipped
  (rewriting Wonderful's absolute paths to `$ORIGIN` / `@loader_path`, so no first-start install); a
  prebuilt DS engine in the full zip (with `engineDir` hashing the compiler's version, not its path; the
  converter's engine too, on every system if A is done, on Windows only if not); and a first-start dialog
  that uses an existing toolchain or SDL3 when one is found. Measured 2026-12-21 on Linux: the
  converter's engine objects are 17 MB, the PC engine's 256 MB (62 MB compressed), which stays a
  first-use build. Also: the editor refuses every Play without a DS toolchain, though Play on PC needs one
  only for a game with sounds (BlocksDS's mmutil makes the soundbank the PC host plays); since
  2026-12-21 the refusal opens a dialog as well as the Output panel's error.

Features we know we want but haven't designed or placed on the roadmap yet. Each needs a design
discussion before it's built.

- ~~Imported textures (Aseprite)~~: designed 2026-11-24, see "Phase 6" above.
- ~~Signals / event bus~~: designed 2026-11-24, see "Phase 4" above (step 4b).
- ~~Rotated collision shapes~~: built in 13d as convex polygons (Minkowski sums, not separating
  axes); measured in F7, see "Phase 13" above.
- ~~Physics bodies~~: built in phase 12 (see above); `RigidBody2D` not planned.
- ~~Text: a `Label` node~~: designed 2026-11-24, see "Phase 5" above. Still open: text in a
  sprite texture (world text), fonts from art files, multi-line text with wrapping, and how the
  text layer behaves once `Camera2D` exists (like Godot's `CanvasLayer`: it does not scroll).
- ~~Audio management~~: designed 2026-11-24, see "Phase 7" above.
- ~~Tweens~~: designed 2026-11-25, see "Phase 8" above (step 8d). Original note:
  Animating a property over N frames with an easing curve (Godot's `Tween`). Fits
  the fixed step (durations in frames, fixed-point easing). Open questions: how a tween refers
  to a property (likely through the registry's property reflection, 1d), storage (a pool), and
  what happens when its target node is freed.
- **Configuration warnings (noted 2026-11-25; built in step 3i, see the editor's steps).** Godot's `_get_configuration_warnings()`: a node
  type lists what's wrong with its setup, shown in the editor (and, until there is one, printed
  by dlscene when it converts a scene). First case: a `Keyboard` with no `label`, so the player
  can't see what they type. Others: a `Button` with no Label child, an `Area2D` with no shape.
- **The other inputs (noted 2026-11-25).** Buttons and the stylus are done (`core/input/`). Still
  to expose, through the same per-frame `input::` queries and the platform layer:
  - ~~Microphone~~: built in phase 18 (a level, the `Mic` button, recordings).
  - ~~Lid~~: built in phase 11 (see above).
  - Not inputs, but readable the same way: ~~the real-time clock~~ (phase 11), ~~the battery
    level~~ (phase 18). DSi only: the two cameras (a separate, larger design).
- **Scripting (measured 2026-11-24: Lua too slow for per-node logic).** A spike on the
  `spike/lua` branch (`spikes/lua/README.md`) ran Lua 5.5.1 in a DS build with one generic
  binding over the type registry, with no engine changes. Measured in melonDS for 64 nodes:
  - Godot-style Lua (`self.position = vec2(x, y)`): 8.5 ms per frame, peaks of 13.7 ms.
  - Lua with an allocation-free API: 3.9 ms.
  - Calling an empty script once per node: 0.7 ms (11 µs per call).
  - The same logic in C++: 44 µs.
  - ROM size: +190 KB.

  So Lua costs about 100 times more per node than C++. It is affordable for a few high-level
  scripts, not for game objects in bulk; it also conflicts with "no heap during gameplay" and
  fixed-point maths.

  **Nim works (spike 2026-11-24, branch `spike/nim`, `spikes/nim/README.md`).** All of Catcher
  is written in Nim, uses the same scene files, and runs in melonDS and the PC host.
  - Nim compiles to C++, so it runs at C++ speed. The ROM is 209 KB against 204 KB.
  - Bindings import the engine's types as they are: `Fx` is `fx12`, so results are bit for bit
    the same.
  - A `nodeType` macro emits each node's C++ class (`DL_NODE`, fields, `DL_TYPE`, forwarders to
    the Nim procs), so the registry and scene files see Nim types like C++ ones.
  - The engine needed no changes.

  Decided 2026-11-24: Nim stays on its branch for now; imported art comes first. Mainstream
  alternatives were considered:
  - Rust can't extend C++ classes and is not higher level.
  - Embedded Swift's ARM9 support is unproven.
  - Zig has no C++ interop.

  Nim fits because it compiles to C++.

  Open before adopting it:
  - stepping through `.nim` source in gdb;
  - Nim panics going to the crash screen;
  - games with several Nim modules;
  - checking types in the bindings, so mistakes don't surface as C++ errors in generated code;
  - keeping the bindings in step with the engine API.

  Separately, C++ code hot reload on the PC host would shorten iteration without changing the
  DS side.
- **Scene file watching: polling vs. OS notifications** (decided 2026-11-23: keep polling for now).
  The PC host checks scene files' time and size every 15 frames (`pc_tools/scene_files.cpp`);
  measured 0.38 ms per check of one file on Windows, about 0.15% of a core, growing with the
  number of files. Event-driven alternatives: per-OS APIs (`ReadDirectoryChangesW`, `inotify`,
  `FSEvents`) or a small library (dmon, efsw); they still need the same "wait until it settles"
  step, because editors save via a temporary file and a rename. Revisit if the cost becomes
  visible (many scene files), and once the editor exists it can tell the running game directly
  when it saves, leaving file watching only for hand edits.
