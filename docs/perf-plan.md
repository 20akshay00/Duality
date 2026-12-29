# Performance pass: the editor and the DS frame (plan, 2026-12-23)

A read-only audit on 2026-12-23 looked for wasted work in four areas: the editor's 3D view, the editor's
frame loop and panels, the DS frame path, and DS physics and effects. Seven pieces came out of it. All
seven are built on branch `perf-audit` (the branches `perf-editor` and `perf-ds` merged), not yet in main.
The owner reviews the branch before merging.

## Status

Passes 1 to 4 are in main. Pass 4 (2026-12-27) is under "Pass 4". The table is pass 1's.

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

DS, melonDS, examples/hedge_wizard replay `replays/burn_and_keep_casting.txt` (casting through the fire),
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
- Lower resolution while orbiting: rejected by the owner (2026-12-24; "looks very weird", the editor
  had it before). The 3D view keeps its fixed scale.
- Approved by the owner (2026-12-24) and done in pass 3: the asset load on a worker thread, the 2D
  sort-and-sweep broadphase, keeping the scene check's result, and the showcase's `keepsMusic`.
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
- The asset reload after an outside change still converts every asset (now on a worker thread,
  pass 3).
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
- (Done in pass 3.) **Scene loads check the scene twice.** `loadScene` runs `checkScene` (a full pass over every record)
  before building; title and menu take about 7.8 ms in `::loadScene`. Scene data is constant, so the
  check's result could be kept per scene after its first load. Recommended: small and contained.
- (Done in pass 3.) **The showcase stops its tune at every vignette.** `SceneTree::changeScene` stops the music unless the
  transition keeps it, and the menu's transitions don't, though the README says the tune plays on. Each
  return to the hub starts the stream again. A one-line game fix (`keepsMusic`), left to the owner since
  the hub tour then no longer measures a stream's start.
- (Done in pass 3.) **The 2D overlap pass tests every detector against every object** (about 30 x 33 in the crowd, 320
  µs). Sorting by x and sweeping would cut it; a general algorithm, so the owner's decision.
- **The crowd's slowest frame is frame 48**, render 6.4 ms once. Not traced.
- **The wizard's "3d send" read 9 ms** in every run of this pass but the first (1.5 ms, the unchanged
  ROM), against 1.5 ms in pass 1. The CPU's stages don't change with it. Unexplained.
- **`clearVram` by DMA fill** would be faster still. It needs a DMA channel the sprite and 3D sends
  use, so a DSi check: not done.
- **Typed node lists** (above) are still the way to cut the walks' per-node cost (collect and propagate
  each about 5 to 8 µs a node).

### Owner checks

- On the DSi: the three replay ROMs (`build REPLAY=...` in examples/hedge_wizard, examples/platformer with
  `START_SCENE=crowd`, examples/showcase); read the overlay's worst second and worst frame.
- On the DSi, the showcase: the hub's tune starting at boot and again after a vignette, with no gap.
  Reads from an SD card may be slower than melonDS's, and the first eighth of a second is all that is
  read before the music starts.
- No DMA or cache code changed; `clearVram` still uses CPU stores.

## Pass 2: the 3D view on real scenes (2026-12-24)

The owner still felt lag orbiting in the 3D view. A scratch program (not committed) loaded
examples/hedge_wizard and examples/hilltop through the editor's own `ProjectAssets`, `PreviewScene` and
`View3DRenderer`, orbited 40 frames and dragged a mesh 40 frames. It also ran main's rendering engine
on the same polygons in the same process, so both were timed under the same load and their pictures
compared. A parallel build loaded the machine at 30 to 100%, so single runs varied by up to 2×.

Where a 1280 × 720 orbit frame went before (wizard `mystic`, 821 polygons, 16 threads): drawing the
polygons and passes 14 to 16 ms, the texture upload about 2 ms, the grid and collision lines 1 ms,
the geometry engine 0.4 ms, building the list 0.05 ms. Moving a node and `preview.update()` cost
0.01 ms. A canvas of 2560 × 1400 is drawn at 1280 × 700 (the pixel budget), so it costs the same.

A sampling profile of one thread put about 75% of the time in polygon drawing (two 64-bit divisions
per pixel for the perspective weights), 10 to 15% in fog, 10% in turning the picture into ARGB and 4%
in the lines. With 16 threads the drawing ran only 3.5× faster than on one: the bands were one per
thread, and the ground's rows hold most of the work.

Two commits on branch `perf-editor-2`:

| Change | Effect |
|---|---|
| aa252581 about four bands per thread, each thread taking the next one left; fog's divisions by its step (a power of two) as shifts | Drawing at 16 threads: wizard `play` 1280 × 720 22.4 → 12.6 ms (best frame), `mystic` 1600 × 940 25.6 → 19.4 ms, looktest `play` 18.0 → 11.5 ms. Means under load 31 → 19 ms. Identical pictures in every frame. One thread unchanged |
| 8accaaa7 the 3D view's SDL texture static instead of streaming | `SDL_UpdateTexture` 1.9 to 3.2 ms → 0.3 to 0.8 ms (Direct3D 11, drawn and presented each frame) |

Tried and dropped: finding hidden pixels from their depth before interpolating the rest, the w
reduction once per line, and the divisions done in double precision with a correction. The pictures
stayed identical but one thread got 5 to 10% slower, so the change was reverted.

Other measurements, wizard and looktest:

- An edit and its undo: `execute` 0.2 to 1.5 ms, each preview rebuild 0.7 to 4.4 ms, then one
  redraw. `writeSceneFile` 0.1 to 1.4 ms for scenes of 1 to 5.5 KB.
- The asset load on opening a game: 0.2 to 0.9 s with the build's texture cache. Without it (a game
  never built in that folder) 26 s for looktest and 44 s for wizard, on the user interface thread.
- Editor startup to the first frame was not timed: the editor can't run here without taking the
  owner's screen. Its parts are the asset load above, the scene's load (0.2 to 1.5 ms) and its
  rebuild (1 to 10 ms).

### Open after pass 2

- The per-pixel divisions remain most of one thread's time. An exact incremental form (the linear
  weight stepped by its quotient and remainder) could remove one of the two. Not tried.
- (Done in pass 3.) The first open of a game whose build has no texture cache took 26 to 44 s with
  no progress shown, on the user interface thread.
- `writeSceneFile` no longer looks slow on these scenes (under 1.5 ms). The 17 KB showcase case was
  not measured again.

## Pass 3 (2026-12-24)

Branch `perf-3`, the four pieces the owner approved on 2026-12-24, merged that day. DS figures are from
melonDS (DS mode), worst second unless named, each read off the replay ROM's overlay.

| Piece | Commits | Result |
|---|---|---|
| D showcase tune | c06f5d5e | The menu's five transitions and `backToHub` keep the music. Hub tour: slowest frame 23.8 -> 23.3 ms, its scene change 20.7 -> 18.4 ms |
| B scene check kept | e42956b4 | A registered scene is checked at its first load only (the figure kept in its `scenes::Registrar`, with the bytes it came from). Hub tour: 7 checks cost 8.7 ms in all, 8 later loads skip theirs; the slowest frame stays within noise (18.4 -> 18.2 to 18.5 ms) |
| C 2D sort and sweep | 876128aa, d03bed1b | Crowd replay: physics 711 -> 522 µs, busy 283 -> 273 ms a second, 0 frames dropped |
| A assets on a worker | e6511618 | The user interface thread does the types (254 to 348 ms on a first load, no `docs.json`) and the registration (under 1 ms); the conversion runs beside it |

### Notes

- **D:** with the tune kept, the hub tour starts its stream once, at boot. No replay measures a
  stream's start after a scene change any more; the tour's worst second (Drift, audio 198 µs) shows
  the stream's ordinary top-ups. A replay that starts a second song would be needed for that.
- **B:** the check costs about 1.2 ms a scene on average, less than pass 2's estimate. The PC host's
  reload gives a scene new bytes (the old ones stay alive), so a reloaded scene is checked again.
- **C:** a second list by the bounding box's left edge lives in the objects, re-sorted by insertion
  each frame; the pairs are sorted back into registration order, so signals keep their order. Both
  lists are singly linked: two pointers would have pushed the crowd scene past its 64 KB of scene
  memory on the PC host (65822 bytes). A test compares 40 frames of 24 mixed shapes against the
  brute-force walk.
- **C, found on the way, fixed:** `CollisionObject2D::overlaps()` (the exact test alone) reported a
  capsule and a circle as overlapping 14.6 px apart when their radii add up to 12 (the circle beyond the
  capsule's end, diagonally). A capsule's end cap is a face whose two corners are one point; when it was
  the deepest face, `positionAlongEdge` called the point "beside the edge" and the end's circle was never
  tested. Shape casts entering past a capsule's end had the same fault. An end cap now always sends
  callers to its circle; tests in `test_convex_polygon.cpp` and `test_point_cast.cpp` fail without it.
- **A:** `ProjectAssets::convert` makes plain data on the worker (no `Texture::find`, no registry);
  `adopt` registers it on the user interface thread after the previews unload. The editor was not
  run (it would take the owner's screen); the parts were timed in the test build (-O1, UBSan): the
  conversion took 73 s (looktest) and 91 s (wizard) there without a texture cache, against pass 2's
  26 and 44 s in the editor's own build. It is the same sequence of converter calls as before, now on
  one worker thread, so the total is unchanged; the user interface thread no longer waits for it.
- Owner decision kept: no splash screen. The notice is in place on the canvas
  (`editor/widgets/asset_load_notice.cpp`, alone so it can be restyled).

### Owner checks (pass 3)

- In the editor: open a game never built in its folder (delete `build/texture_cache` in a copy of
  examples/hedge_wizard). The panels should open at once, the canvas show "Converting the game's assets: n
  of m" with the file, and the scene appear when it ends; Output says how long it took.
- During that load: edit the scene (the edit should show after the swap), save an art file (the load
  restarts), close the game, open another, and quit the editor (it waits for the current file).
- A reload after saving an art file: the old preview stays with one line over it, then updates.
- Select a model in FileSystem during a load (it converts on the user interface thread beside the
  worker; nothing should break).
- On the DSi, the showcase: the hub's tune playing on through every vignette.

## Pass 4: a sampling profile of the DS (2026-12-27)

Branch `perf-4`. Measured in melonDS (DS mode). A profiler (then a scratch file, now `build PROFILE=1`) sampled the running
instruction 4,200 times a second with timer 3 and wrote the counts to the emulated SD card. It showed where a
whole frame goes, which the hand-placed timers of the earlier passes could not.

| | wizard before | after | crowd before | after |
|---|---|---|---|---|
| render, worst second | 4376 µs | 3184 | 2426 | 2079 |
| physics, worst second | 31 µs | 29 | 696 | 625 |
| slowest frame | 6.6 ms | 5.2 | 8.7 | 4.9 |
| busy, worst second | 362 ms/s | 287 | | 237 |

The crowd's "before" was read with the profiler on, which adds a little, and its worst second is not the same
second before and after. The profiler's own mean for its frame went from 4.54 to 3.81 ms before the tile
animation change. 120 pictures from 15 replays on the PC host are identical to main's.

### What changed

- **3D pictures a frame late, fixed.** This was the unexplained 9 ms "3d send". A list that ended just after a
  VBlank held the geometry engine until the next one, so the next list ended late too, for the rest of the
  scene. The picture was a frame behind the 2D layers and the input, and no mesh was culled. In the wizard's
  replay all 500 sends after the first were late, and now 3 are (`platform/three_d/late_swap.h`). Not with
  dual-screen 3D or SubViewports, whose pictures come in turn.
- **Particle quads.** A quad with a polygon ID of its own is written in one call, camera-facing quads skip the
  products with constant axes, and the list's counters stay in registers. `GeometryList::add` likewise.
- **Software divisions and 64-bit products.** The skeleton and animation files are ARM, and the mesh casts use the
  hardware divider.
- **No 3D pass without 3D nodes.** `SceneTree` counts them. The three walks cost a 2D game with 84 nodes 0.44 ms a
  frame.
- **One question per node type.** The renderers keep which of their node types a type is in its `TypeInfo`, in
  place of a dozen tests per node per walk. This takes most of what typed node lists would have saved.
- **Animated tiles** are drawn again alone when they step. The whole window was rebuilt, up to 4 ms, which was the
  crowd's slow frame 48.
- **Areas on tiles**: nothing is compared while no area listens.
- **Comparing the text maps in `present()`**, found by the first run of the finished profiler (`build PROFILE=1`,
  tools/ds_profile.py). The C library's `memcmp` goes byte by byte and took 1.5 ms of every frame, in every game,
  outside the stages that `FrameWatch` times. It is now a word loop in ITCM.

The earlier suspects (`SpringArm3D`, `BoneAttachment3D`, and `updateCameras`) are not among the wizard's larger costs.

### Open after pass 4

- The wizard's process (1.0 ms) is mostly the character's collisions with the level's triangles, spread over many
  functions. No single one stands out.
- `forEachCamera` still walks the tree, 40 µs in the wizard.
- The hub's return from Paint is unchanged: 23.6 ms once, 18.7 of it the scene change.

### On a DSi (2026-12-28)

`build CHECKS=replays/dsi.list` in examples/showcase, twice, and the wizard's replay, all sent by tools/dsi_session.py.
All 21 replays ended in melonDS's states both times, and the owner found picture and sound fine.

- The wizard's "3d send" is at most 1.9 ms, so the late-list fix holds. Its frames average 5.7 to 7.1 ms.
- Frames take about 1.5 to 2.5 times as long as in melonDS, which has no model of the memory cache. The heaviest
  scene, `hoists`, peaks at 9.4 ms.
- Saving to or loading from the card takes one frame of 19 to 32 ms, and opening the first ROM file 23.5 ms.
- **Starting the microphone stopped the game for 328 ms**, seen on entering the showcase's Lantern: libnds waits for
  the ARM7, which spends 320 ms in a loop while a DSi's audio codec powers up. Fixed the same day
  (`duality/platform/nds/microphone.cpp`; site/internals/sound.md, "The microphone"). In a second run the microphone
  took 330 ms to start, no frame near it took more than 18.3 ms, and a second visit had no slow start. The owner saw the
  light follow their breath both times and heard no gap in the music.
