# Performance pass: the editor and the DS frame (plan, 2026-12-23)

A read-only audit on 2026-12-23 looked for wasted work in four areas: the editor's 3D view, the editor's
frame loop and panels, the DS frame path, and DS physics and effects. Seven pieces came out of it. All
seven are built on branch `perf-audit` (the branches `perf-editor` and `perf-ds` merged), not yet in main.
The owner reviews the branch before merging.

## Status

| Piece | State |
|---|---|
| 1 editor build flags | ba701fc3. Main already built the 3D rasterizer at -O2 without UBSan; `display_emulator.cpp` (the 2D compositor) was the one model file still at -O1 with UBSan. Every `ds_display/` file now builds at -O2 in every editor profile but debug; the tests keep UBSan |
| 2 editor work per edit and per frame | fc18d1ce, fdfa06a0, 947704cc. A command writes the scene once; instanced scenes are parsed once and kept; hidden panels skip their work; the editor's own scene and chip sound writes are marked seen; the editor waits for events after 750 ms without input; the type catalog finds by halving |
| 3 3D view and Screens redraw | 763bcf1d. A persistent pool of band threads; the free view, Screens and Through Camera3D draw again only after a change |
| 4 3D transforms | a6ad3cea. A Node3D rebuilds its global transform only when its own fields or its parent's transform changed; `node3d.cpp` is ARM |
| 5 physics | cfe85eba. Box test before the exact test in both overlap passes; 3D world shapes kept while nothing moved; mesh queries take the stored inverse placement and reject triangles by plane; 2D casts and shapes are ARM |
| 6 3D renderer | 9d15a270. Renderer and particles are ARM, `GeometryList::add` in ITCM; the rotation and scale split and the fog table are kept; a particle quad is written in one call |
| 7 type checks and y-sort | 0ae3a39f. `is<T>()` reads one ancestor entry; the y-sort reads each key once and no longer allocates |

Tests: the full `tools\test.cmd` passed on each branch (1321 and 1323 tests). The merged branch builds the
editor. Nothing has been seen in the running editor or on the DSi yet.

## Measured

DS, melonDS, examples/wizard replay `replays/burn_and_keep_casting.txt` (casting through the fire),
worst second, 0 frames dropped before and after:

| Stage | Before | After |
|---|---|---|
| propagate | 2179 µs | 539 µs |
| render | 8574 µs | 4537 µs |
| process | 1287 µs | 990 µs |
| physics | 183 µs | 26 µs |
| 3D send | 2842 µs | 1474 µs |
| slowest frame | 12.9 ms | 6.7 ms |
| busy time | 737 ms a second | 369 ms a second |

The drop in the 3D send has no explanation yet. The 2D overlap pass has no replay and was not measured.

Editor, a scratch program (not committed) drawing 144 boxes and 100 lines at 1600×940 through
View3DRenderer: about 11.0 ms a picture before and 9.7 ms after on a quiet machine, 36.6 ms and 20.5 ms
with a parallel build running. An unchanged frame costs about 0.12 ms. One property change on the
showcase's `shelf` scene (139 nodes) costs 1.9 ms, of which writing the scene is 1.7 ms; before, the scene
was written three times. Listing the one-screen scenes over 23 scenes went from 6.5 ms to 2.1 ms.

## Owner checks

- Delete `build/editor/obj/duality/platform/pc/ds_display/` once in the main folder after merging: make
  doesn't track flags, so the old object stays otherwise.
- In the editor, the cases the idle wait and the redraw skipping could break:
  - a tooltip after hovering still;
  - the caret blinking in a focused text field;
  - an Inspector animation or particles preview, played and stopped;
  - an animated sprite selected in FileSystem, and a model, which keeps turning;
  - Screens and Through Camera3D after an undo, a language change, and a change to the scene beside them;
  - a saved scene, then its instancer edited in another tab;
  - chip sound slider drags, with no "converting them again" in Output;
  - a file dragged in from Explorer while the FileSystem tab is hidden;
  - the navigation region and path tools;
  - screen plan changes in Project Settings, shown in Screens (these rely on a safety redraw every 30
    frames).
- On the DSi, the wizard replay ROM: more code runs as ARM and from ITCM (14 KB of 32 KB before). No DMA or
  cache code changed.

## Decisions

- The editor's default profile stays development (UBSan while working on duality); only the DS display
  models are always optimised.
- Lower resolution while orbiting: not done. About 10 ms for 1.5 million pixels fits a 60 Hz frame.
  Revisit if a heavy real scene still lags.
- Node3D compares its fields with the ones it last built from, instead of a dirty flag set by writers:
  scripts, tweens, keyframes and the editor write the public fields directly.
- 2D transforms keep rebuilding every frame: a Node2D product is about a third of the 3D one.
- The scene cache in the editor is keyed on the scene's text and file time, not on revisions: the editor
  writes scene files from too many places to invalidate by event.

## Open

- **Typed node lists** in place of about 9 tree walks a frame (and the 2D renderer skipping 3D subtrees).
  Both need a record of which subtrees hold which node types, kept current. A redesign: owner's decision.
- **AnimationPlayer resolving its tracks once.** A node freed mid-animation would leave a dangling
  target; today the lookup panics instead. Needs a rule for invalidating.
- **Overlapping the 3D list send with the CPU's work** (up to about 1.5 ms of headroom on heavy frames).
  Left because of the cache flush and the DMA channel the sprite table copy uses; needs a DSi check.
- **Skipping repeated material commands** and a CPU sphere test before the geometry engine's box test.
  Small gains in the wizard level (8 meshes); a larger level may change that.
- **Propagate is still 539 µs for about 40 nodes** and process 990 µs. Suspects: SpringArm3D's ray cast,
  BoneAttachment3D's `getEuler`, `updateCameras`. Not profiled.
- **`writeSceneFile` takes 1.7 to 4.5 ms for a 17 KB scene**, slow for its size.
- The asset reload after an outside change still converts every asset, on the UI thread.
- The project folder scans (every 0.5 s and 1 s) still run on the UI thread.

## Pass 2: DS (2026-12-24)

Branch `perf-ds-2`, four commits, not in main. Measured in melonDS (DS mode, JIT off) with replay
ROMs, worst second unless named.

### Replays

- `examples/platformer/replays/crowd_run.txt`, scene `crowd` (`build START_SCENE=crowd REPLAY=...`):
  12 moths round the walker, each an Area2D with a sprite that detects the walker and the other moths,
  a label changing every frame, the map scrolling, coins bursting, dust. Twelve, not more: the level
  already takes most of the 64 KB of scene memory on the PC host.
- `examples/showcase/replays/hub_tour.txt`: the hub into Lantern, Mirror, Drift and Paint and back.
  Swarm is left out: from the hub it needs 59410 bytes of scene memory on the PC host, 56640 are free.
- The overlay and the log now also give the slowest single frame of the run (f50bf384).

### Measured

| | wizard before | after | crowd before | after | hub tour before | after |
|---|---|---|---|---|---|---|
| process | 997 µs | 993 | 631 | 619 | 61 | 62 |
| propagate | 537 µs | 534 | 1478 | 471 | 266 | 96 |
| physics | 26 µs | 26 | 915 | 744 | 6 | 6 |
| render | 4440 µs | 4258 | 3470 | 2876 | 3515 | 3276 |
| slowest frame | 6.5 ms | 6.4 | 10.2 | 8.4 | 34.1 | 23.8 |
| busy | 364 ms/s | 352 | 393 | 286 | 256 | 233 |

The hub tour's slowest frame is the return to the hub from Paint: scene change 30.9 ms before, 20.7
after. Frames dropped stay at 0, 0 and 3. Its audio stage rose from 40 to 191 µs a frame in the worst
second: the stream's top-ups after a start, spread over the frames that follow it.

### What changed

- 7dfbd560: a `Color` product divided by 31 and 255 in software for every Node2D every frame. It now
  passes plain white through and divides by multiply and shift (exact, checked at compile time).
  `Node2D::transformUnder` skips the product for unturned, unscaled nodes. `Node2D::propagate` and the
  tree walk run from ITCM with their helpers inlined: without `DL_HOT_HELPER` they stayed Thumb calls
  out to main RAM (seen in the disassembly). `Renderer::collect` reads a node's type once.
- 008b8ac8: `clearVram` writes words, four a turn.
- 5b6eafb1: a streamed song's start read the whole 32 KB ring (13.5 ms); it now reads 4 blocks, and each
  update at most 4 more.

ITCM holds 17.2 KB of 32 KB in the wizard ROM (14 KB before).

Where the crowd's time goes after the changes, per frame (scratch ticks, not committed): the tree walk
about 440 µs for 84 nodes, `moveAndSlide` 210, the world shapes 340 and the pair loop 320, the
renderer's collect 650, sprites 680, text 270.

### Tried and dropped

- `physics_server.cpp` as ARM: no change (the pair loop 321 -> 364 µs, within its noise).
- `renderer.cpp` as ARM: its `DL_HOT` declarations clash with the file's ARM pragma. Not pursued.

### Open

- **The wizard's propagate (534 µs) and process (993 µs)** were not reached; the 3D suspects from pass 1
  stand. Recommendation: the same scratch probes round `SpringArm3D`, `BoneAttachment3D` and
  `updateCameras` first.
- **Scene loads check the scene twice.** `loadScene` runs `checkScene` (a full pass over every record)
  before building; title and menu take about 7.8 ms in `::loadScene`. Scene data is constant, so the
  check's result could be kept per scene after its first load. Recommended: small and contained.
- **The showcase stops its tune at every vignette.** `SceneTree::changeScene` stops the music unless the
  transition keeps it, and the menu's transitions don't, though the README says the tune plays on. Each
  return to the hub starts the stream again. A one-line game fix (`keepsMusic`), left to the owner since
  the hub tour then no longer measures a stream's start.
- **The 2D overlap pass tests every detector against every object** (about 30 x 33 in the crowd, 320
  µs). Sorting by x and sweeping would cut it; a general algorithm, so the owner's decision.
- **The crowd's slowest frame is frame 48**, render 6.4 ms once. Not traced.
- **The wizard's "3d send" read 9 ms** in every run of this pass but the first (1.5 ms, the unchanged
  ROM), against 1.5 ms in pass 1. The CPU's stages don't change with it. Unexplained.
- **`clearVram` by DMA fill** would be faster still. It needs a DMA channel the sprite and 3D sends
  use, so a DSi check: not done.
- **Typed node lists** (above) are still the way to cut the walks' per-node cost (collect and propagate
  each about 5 to 8 µs a node).

### Owner checks

- On the DSi: the three replay ROMs (`build REPLAY=...` in examples/wizard, examples/platformer with
  `START_SCENE=crowd`, examples/showcase); read the overlay's worst second and worst frame.
- On the DSi, the showcase: the hub's tune starting at boot and again after a vignette, with no gap.
  Reads from an SD card may be slower than melonDS's, and the first eighth of a second is all that is
  read before the music starts.
- No DMA or cache code changed; `clearVram` still uses CPU stores.
