# Onboarding course: the outline (O-0, 2026-12-03)

The detailed outline for chapters O-1 .. O-11 of docs/docs-site-plan.md. A chapter's session reads
its section here, the plan's *Writing rules*, and the files its section names. Numbers are not
repeated here: each chapter links to the section of `site/onboarding/numbers.md` named in its
"Numbers" line (every row there has its GBATEK section). Terms go in `site/onboarding/glossary.md`
(Sphinx `{glossary}`; chapters use `` {term}`VRAM` `` on first use).

A chapter section may end with **Facts**, each with where it was confirmed. Write from those without
checking them again, check only the "Open" line, and add what the session had to find out.

Every chapter has the plan's five parts: what the hardware has; the budget; demonstrations; what
duality does by default; the setting to change, then the example project.

Widgets: **new** ones are built in W-1 (the kit) or in the chapter's session; **from X** means a
walkthrough widget reused, rewritten on the kit and with the reader's wording, not copied as is.

Example projects live in `examples/course/NN-name/` (one game each, a few nodes, a README naming what
to try). The folder is created by O-1.

Things the course says that no document states, so they are measured on a DSi before the chapter that
needs them is approved (each has a "measure" line below):
- how many sprites one line can draw (O-5);
- how much 3D one line can draw before lines come out wrong (O-8).

---

## O-1 The machine at a glance

Numbers: *Processors and memory*, *The display and the frame*.
Read: `docs/learning/pc-host.html` (section 6), `duality/platform/nds/platform.cpp` (`init`, `requireDSi`),
`duality/core/memory/bump_allocator.h`, CLAUDE.md's *Rules*.

1. Two processors: the ARM9 runs the game, the ARM7 runs sound, touch, X/Y, the lid, Wi-Fi.
   They share main RAM and pass messages (the IPC FIFO, named only).
2. Memory, from fastest to slowest: TCM, cache, main RAM. The effective ARM9 speed in main RAM is far
   below 67 MHz (GBATEK: "barely about 8..16 MHz" on cache misses). Why duality keeps hot code small.
3. The frame: 263 lines, 59.83 a second; 1,120,380 ARM9 cycles per frame; drawn lines vs V-blank.
   A frame that runs long repeats the previous picture (the game slows, it doesn't tear).
4. No FPU: fixed point (`fx12`), the hardware divider and square root.
5. DS and DSi: 4 vs 16 MB, 67 vs 134 MHz; DS mode vs DSi mode.

Widgets:
- **new** the frame as time: 263 lines with the current line moving, V-blank shaded, a bar for the
  game's work that can be dragged past the end (the frame repeats). From ds-video.html section 7's
  timeline.
- **new** memory speed: the same loop over data in TCM, in cache, in main RAM, as cycles (GBATEK's
  numbers), on a log scale.
- **new** fixed point: a number line where `fx12` steps show; type a value, see its stored integer and
  its error.

Duality by default: game code on the ARM9; the ARM7 runs BlocksDS's Maxmod program; DSi mode raises the
clock to 134 MHz; all maths in `fx12`; no heap use during gameplay (bump allocators, pools, panics
when full).
Setting: `project.json` `"console": "DS"` or `"DSi"` (Project settings); what a DSi-only build gains
(its data in the extra RAM) and loses (it won't start on a DS).
Example: `01-machine`: a scene that prints the frame's cycle use and the console's mode; a button
that adds work until frames repeat.

## O-2 Two screens, two 2D engines

Numbers: *The display and the frame* (screens, swap bit), *Video memory* (most each engine can be
given).
Read: `docs/learning/scenes.html` (Dual/Single layout, per-screen scenes), `docs/learning/screen-plan.html` sections
1-2, `duality/nodes/tree/scene_stage.h` (`swapScreens`).

1. Each screen is drawn by its own 2D engine; they share nothing on screen: a picture shown on both is
   in memory twice.
2. Main vs sub: what only the main engine has (3D, capture, up to 512 KB of backgrounds, 256 KB of
   sprites, bitmap layers over 128 KB).
3. Which engine is on which screen is one bit, so it can change between frames.
4. The engines' picture: four background layers and 128 sprites, combined by priority (details in
   O-4..O-7).

Widgets:
- **new** the two engines side by side, each with its layers and sprites, feeding a screen; a toggle
  swaps the screens.

Duality by default: the main engine on the top screen. `Engine` (Main, Sub) vs `Screen` (Top, Bottom)
in the API.
Setting: a scene's `"layout"`: Dual (one tree for both screens) or Single (one tree per screen;
`startScene`, `startSceneOther`); `app::stage().swapScreens(...)`.
Example: `02-screens`: two Single scenes, one per screen, and a button that swaps them.

## O-3 VRAM

Numbers: *Video memory*.
Read: `docs/learning/ds-video.html` section 2, `docs/learning/3d.html` sections 4-5, `duality/platform/vram_recipe.h`.

1. What VRAM is and why it is separate from main RAM; the nine banks and their sizes.
2. A bank has one use at a time, and each bank allows only some uses (the table in *Numbers*).
3. The trade: textures need A-D, which 2D also wants; why every 3D setup gives 2D something up.
4. Fixed memories beside VRAM: OAM (1 KB) and palette memory (1 KB) per engine.
5. Writes of single bytes to VRAM are lost (relevant only to engine code; one sentence).

Widgets:
- **new (W-1's demo)** the bank map: nine bars to scale, each with a use picked from a menu that
  offers only the uses that bank allows; a summary of what each engine and the 3D engine got;
  duality's four built-in recipes as presets; a conflicting choice is refused with the reason (same
  rules as `recipeProblem`).

Duality by default: the "2D" recipe: 128 KB each of sprites and backgrounds per engine, extended
palettes for both.
Setting: `"vramRecipe"` in `project.json` or a scene ("2D", "3D", "3DBigTextures", "3DAllVram", or
a game's own nine banks); `app::stage().setVramRecipe(...)`. The error when a scene's needs don't fit
(the converter's check and the run-time panic): show the message.
Example: `03-vram`: one scene per recipe, each showing what it still allows.

## O-4 Backgrounds and tile maps

Numbers: *Backgrounds*.
Read: `docs/learning/tilemaps.html` section 1, `docs/learning/screen-plan.html`, `docs/learning/compositor.html` section 1
(the layers as matrices).

1. A background is a map of tiles; why tiles (a 256x192 screen of unique 8x8 tiles is 768 tiles;
   repeated ones cost nothing).
2. Kinds of layer and the modes: text, affine, extended, bitmap; which layers allow which.
3. Scrolling and rotation are registers, so moving a layer costs nothing per pixel.
4. Memory: tiles and maps share the engine's background memory; 1024 tiles per map.

Widgets:
- **new** tiles and a map: a small picture cut into tiles, duplicates merged, a counter of unique
  tiles against 1024.
- **from screen-plan.html** the layout of the 128 KB background memory as roles are chosen.

Duality by default: mode 5 on both engines; BG0 debug text, BG1 labels, BG2/BG3 images (256 colours,
extended palettes, rotate and scale); 1024 tiles shared by both image layers.
Setting: `"screenPlan"` (Project settings; a scene's Plan button; `setScreenPlan`); a
`TileMapLayer` or `Background2D`'s `layer`; the import settings of a background image.
Example: `04-backgrounds`: a scrolling TileMapLayer and a turning Background2D, with the tile count
shown.

## O-5 Sprites

Numbers: *Sprites*.
Read: `docs/learning/ds-video.html` sections 3-6, `docs/learning/art.html` sections 2-6, `docs/learning/3d.html` section 5g.

1. OAM: 128 entries per engine; what an entry holds; the 12 sizes, so a 40x40 picture is a 64x64
   sprite (or two).
2. Rotation and scaling: 32 settings per engine, shared; double-size to avoid clipping corners.
3. Sprite image memory: paid once per image per screen, not per sprite; fragmentation.
4. The per-line limit: too many sprites on one line and some vanish. **Measure** on a DSi with the
   example project before the chapter is approved (GBATEK gives only the Game Boy Advance's figure).
5. Bitmap sprites; sprites drawn through 3D when there are more than OAM holds.

Widgets:
- **from ds-video.html** texture uploads: sprites entering and leaving, images in the 128 KB, shared
  images costing once.
- **new** OAM counter: add sprites, see 128 and 32 fill; a 129th is left out.
- **new** size fitting: draw a sprite's size, see the hardware size it needs and the waste.

Duality by default: `Sprite2D` / `AnimatedSprite2D` share one image per texture per screen; the
renderer sorts by z and shares rotation settings; extras past 128 are counted in the resource monitor;
with a 3D recipe, sprites may become 3D quads.
Setting: a sprite's texture import settings (4bpp/8bpp); `zIndex`; the recipe's sprite memory.
Example: `05-sprites`: a button adds 16 sprites at a time on one line, with OAM and per-line counts.

## O-6 Colour and palettes

Numbers: *Colour and compositing* (colour, palettes, extended palettes, transparency).
Read: `docs/learning/art.html` sections 2, 3, 5, 11; `docs/learning/ds-video.html` section 4 (palette widget).

1. 15-bit colour: 32 levels per channel; what happens to a 24-bit image (banding).
2. Palettes: pixels are numbers; 16-colour and 256-colour images; colour 0 is transparent.
3. Palette memory and extended palettes: how many different 16- and 256-colour palettes fit per
   screen.
4. Cheap effects from palettes: flashes, team colours.
5. What art import does: reduce to 15 bits, build a palette, merge tiles.

Widgets:
- **from ds-video.html** palette recolouring: change an entry, every pixel using it changes.
- **new** 24-bit to 15-bit: a gradient before and after, with the step visible.
- **new** palette slots: add images of 16 and 256 colours, see the slots fill per screen.

Duality by default: 8bpp sprites and backgrounds from extended palettes; palette slots
reference-counted per screen; `render::setPalette` for the procedural palette.
Setting: import settings (colours, bpp); what the converter's warnings mean.
Example: `06-palettes`: one sprite recoloured four ways by palette alone.

## O-7 Layering, transparency and windows

Numbers: *Colour and compositing* (priorities, blending, master brightness, windows, mosaic),
*The display and the frame* (H-blank).
Read: `docs/learning/compositor.html`, `docs/learning/transitions.html` sections 2-3 and 6.

1. Priorities: 0-3 on layers and sprites; ties.
2. Blending: one effect per engine; first and second targets; why "transparency between any two
   things" isn't available; fades by brightness only (to white or black).
3. Windows: two rectangles and a sprite shape; what each region shows.
4. Mosaic.
5. Per-line changes in H-blank: gradients, waves, perspective floors, and their limits.

Widgets:
- **from transitions.html** the hardware effects, live: blending targets and weights, brightness,
  windows, mosaic.
- **new** priority stack: layers and sprites as cards with priorities 0-3; the visible order.
- **from compositor.html** a line effect over a picture.

Duality by default: `modulate` and translucency mapped onto the one blend; transitions use windows
and brightness; `ScreenEnvironment` holds a screen's effects; three windows per screen, extras counted.
Setting: `modulate`, `ScreenWindow`, `ScreenEnvironment`, `LayerEffect` / `WaveEffect` /
`GradientEffect` / `PerspectiveEffect`; transitions on scene changes.
Example: `07-layers`: a sprite behind a tree trunk and in front of the leaves, a window, a fade.

## O-8 3D

Numbers: *3D*, *Video memory* (texture banks).
Read: `docs/learning/3d.html` sections 0-6 (its Glossary), the 3D node headers it names.

1. Briefly, how 3D is drawn: vertices transformed, polygons filled (3d.html section 0 in the reader's
   terms).
2. One 3D engine; its picture is the main engine's BG0, so 2D still goes over and under it.
3. Per frame: 2048 polygons, 6144 vertices (a quad is one polygon and four vertices).
4. Per line: limited work; too much on one line draws wrong. **Measure** before the chapter is
   approved; until then say "not documented" and show the symptom.
5. Textures: formats, sizes, memory from banks (link O-3); texture palettes.
6. Fog, toon shading, edge marking, translucency.
7. 3D on both screens: alternate frames with display capture, 30 frames a second each.
8. Fixed point in 3D: vertices within ±8 units of a mesh's origin.

Widgets:
- **from 3d.html 5f** a frame's budget: meshes added, polygons and vertices against 2048 / 6144.
- **new** texture memory: textures of each format packed into the recipe's banks.
- **from 3d.html section 6** frame stepping of both-screens capture.

Duality by default: no 3D until a scene uses a 3D recipe; `MeshInstance3D`, `Camera3D`,
`DirectionalLight3D` (4 at most), `ScreenEnvironment`'s fog, toon and edges; counts in the resource
monitor.
Setting: `"vramRecipe"` ("3D", "3DBigTextures", "3DAllVram"); material import settings.
Example: `08-3d`: a turning mesh over a 2D background, with the budget shown.

## O-9 Sound

(Written 2026-12-06. Facts found then that no document had: Maxmod gives a new sound a free channel,
else the lowest-numbered released effect (`audio::play`'s), never a song's playing note or a node's
effect, else none (`third_party/maxmod/source/core/mas_arm.c`, mmAllocChannel).)

Numbers: *Sound, input and saves* (sound rows).
Read: `docs/learning/sound.html` sections 2, 7, 11, 12; `docs/learning/streaming.html` sections 1, 6.

1. 16 channels played by the ARM7; formats; square-wave and noise channels.
2. Music as modules (patterns playing samples) rather than recordings, and why (memory).
3. Streamed recordings from the cartridge: cost in ROM, RAM and ARM9 time.
4. Channels at run time: music and effects share 16.
5. The microphone.

Widgets:
- **from sound.html** channels at run time (effects over a song).
- **from sound.html** chip sounds: try a square wave and noise.
- **new** memory of one minute of music: module vs 8-bit vs ADPCM vs streamed.

Duality by default: Maxmod on the ARM7; effects marked interruptible; streamed music from NitroFS.
Setting: `AudioStreamPlayer`; which sounds stream (the build's sound settings); chip sound presets.
Example: `09-sound`: music, an effect on a button, a chip sound on another.

## O-10 Time and memory

Numbers: *Processors and memory*, *The display and the frame*.
Read: `docs/learning/pc-host.html` section 6, `duality/core/memory/bump_allocator.h`,
`duality/pc_tools/monitor/resource_snapshot.h` (the monitor's rows).

1. The frame budget in practice: what takes time (main RAM access, divisions, copies).
2. Measuring: `platform::ticks()`, on the DS, never the PC (the PC is thousands of times faster).
3. Memory without a heap during gameplay: bump allocators, pools, and the panic when full; why.
4. The resource monitor (F4): every row and the limit it watches.
5. When the PC host and the DS disagree: speed, the cache and DMA, unaligned loads, pointer sizes.

Widgets:
- **new** bump allocator vs heap: allocations and frees over time, fragmentation in one, none in the
  other.
- **new** the monitor: a still of F4 with each row labelled (no live engine until X-1).

Duality by default: pools per node type; the scene's load check on the DS.
Setting: pool sizes (where set); `DL_HOT` for per-line code.
Example: `10-budget`: a scene that fills a pool until it panics, and one that runs long.

Facts (collected 2026-12-06 from archive/architecture.md and the code; a chapter session checks only "Open"):
- Frame: one fixed step per V-blank, no `dt`; an overrun repeats the frame (archive/architecture.md, *Frame
  pipeline*). When frames repeat on the DS, a log line once a second names the slow parts (O-1 says so).
- Scene memory: one `BumpAllocator`, `DL_SCENE_MEMORY` bytes, default 64 KB, "about 650 Sprite2Ds on the
  DS" (`core/memory/engine_limits.h`); the two screens' trees share the block from its two ends
  (`nodes/tree/scene_stage.h`); freed whole on a scene change; a game sets it in Project Settings > Engine limits (project.json's
  `"limits"`, `core/memory/engine_limits.h`).
- Frame memory: `DL_FRAME_MEMORY`, default 16 KB, reset every frame (same files).
- Spawning: `ScenePool<T>`, slots taken from scene memory in the owner's `ready()`, slot size computed by
  the loader; a full pool panics (archive/architecture.md, *Spawning*). `queueFree()` is applied at the frame's end.
- Exhaustion stops with budget, usage and scene name (archive/architecture.md, *Memory*).
- Cost seen: the whole engine ~5% of a frame for 13 nodes; debug text ~2% of a frame per printed line
  (archive/architecture.md, *DS renderer*, melonDS).
- The monitor (F4): tabs Overview, Sprites, Graphics memory, Memory, Sound, Time; exact counts from the
  engine's books except node sizes, which are the PC's (8-byte pointers); Time is PC microseconds, not
  DS time (archive/architecture.md, *Debug tools*). It doesn't show RAM as a whole (docs/learning/phase-log.md, "Not done").
- Measuring: `platform::ticks()` / `ticksToMicros`, `app::frameTimes()` (raw ticks, 11 timer reads a
  frame) (CLAUDE.md, archive/architecture.md *Debug tools*).
- PC vs DS: the ARM9 silently misreads unaligned 32-bit loads (archive/architecture.md, line ~239); melonDS
  emulates neither the cache nor DMA's view of it, and DMA can't read DTCM (the stack) (CLAUDE.md
  *Rules*; the Keyboard's blank tiles, archive/architecture.md *Phase 10*).
- Found in O-10: the load check is `loadScene`'s pass 1 ("scene '%s': needs %lu bytes of %s memory,
  only %lu of %lu free", `nodes/io/scene_loader.cpp`); it ignored the other screen's share of
  the block until O-10 fixed it (`available()`). `Pool<T, N>` no
  longer exists, only `ScenePool<T>`. The monitor's memory rows: `resource_snapshot.cpp`'s table.

## O-11 Input and saves

Numbers: *Sound, input and saves* (buttons, touch, save chips).
Read: `docs/learning/keyboard.html` sections 1-4, `docs/learning/save-data.html` sections 2-7,
`docs/learning/transitions.html` section 9 (input actions).

1. Buttons, the touch screen (bottom only; calibrated), the lid; X, Y, touch and lid come through the
   ARM7.
2. Input actions instead of buttons.
3. The on-screen keyboard.
4. Saves: cartridge chips exist (one table) but homebrew writes files to the SD card; where the file
   lives on a DSi, a flashcart, melonDS and the PC; when saving fails.

Widgets:
- **new** touch: a 256x192 screen that reports the pixel, and why only the bottom one.
- **from save-data.html** a new version of the game reading an old save.

Duality by default: `input.json` actions; `Keyboard`; `DL_SAVE` structs written to
`<drive>/data/<NAME>/save.sav`, mounted on first use.
Setting: `input.json` (Project settings, Input map); `save::` calls; melonDS's DLDI setting for
testing.
Example: `11-input-save`: actions, a name typed on the Keyboard, saved and loaded.

Facts (collected 2026-12-06 from archive/architecture.md and the code; a chapter session checks only "Open"):
- Actions: `input::pressed` / `held` / `released`, names hashed while compiling (`Action::named` at run
  time); held while any of its buttons is down; built in `ui_accept` (A, Start), `ui_cancel` (B),
  `ui_up/down/left/right`; at most 32 (`DL_INPUT_ACTIONS`); an unknown name panics; `input.json` is
  compiled by dlscene, every mistake reported with file and action (archive/architecture.md, *Built in 8e*).
- Touch isn't an action: `input::touch()`, in bottom-screen pixels, with pressed, start and drag
  (`core/input/input.h`). The microphone is the `Mic` button (O-9 covers it).
- The lid: the engine owns sleep (`disableSleep()`); on the closing frame every node gets `onLidClosed()`,
  the frame finishes, then sleep between frames, so a save is never cut; `onLidOpened()` after;
  `os::setSleepOnLid(false)`; `input::lidClosed()` / `lidJustClosed()` / `lidJustOpened()`. PC host: F3
  (archive/architecture.md, *Phase 11*). Sleep on a real DSi: not yet checked.
- Keyboard: one image on the bottom screen's image layer, 43 keys, 3 pages, 240 tiles for the default;
  d-pad, A types, B deletes / cancels, Start submits, L is Shift; signals `textChanged`, `submitted`,
  `cancelled` (archive/architecture.md, *Phase 10*).
- Saves: files on the SD card through FAT, `sd:/` on a DSi, `fat:/` through DLDI on a DS; at
  `<drive>/data/<NAME>/<slot>.sav` (**the outline above says `save.sav`: the slot names the file**);
  a `DL_SAVE` struct, at most 4 KB (`DL_SAVE_BYTES`); fields matched by id, so a newer version reads an
  old save; written as `.tmp`, then renamed, never half-written; no storage (melonDS without DLDI) means
  `save::available()` false and the game runs, never a panic; a store took 2.5 ms in melonDS; mounting
  (~20 KB cache) on the first save call. PC host: SDL's preference folder or `DUALITY_SAVE_DIR`
  (archive/architecture.md, *Phase 9*).
- Open: a store's time on a real DSi (the example measures it).
- Found in O-11: touch calibration is libnds's `touchRead` (`platform/nds/platform.cpp`), from the two
  calibration points in the firmware's user settings (`calX1`.. in libnds's `system.h`). The DS has 12
  buttons, not 10 (numbers.md fixed); the ARM9 reads 10, X and Y come through the ARM7. Renaming the
  `DL_SAVE` struct makes old saves Corrupt (its type id is in the header) unless `DL_SAVE_AS`.
