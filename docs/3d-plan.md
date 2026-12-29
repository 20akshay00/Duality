# The 3D plan (agreed in outline 2026-11-29)

Full 3D games on the DS, with every trick of the hardware reachable: the same principle as 2D
(nodes -> a plan the game can override -> raw hardware state, emulated on the PC -> libnds).

**One piece per session.** To catch up, a session reads: this file's *Status* and *Decisions*, its
own piece, and only the files the piece names. Earlier pieces' decisions are in 3d-decisions-done.md:
grep it for what the piece builds on, don't read it whole. At the end the session updates *Status*
(one line: date, commit, 3d.html section), records new decisions under a "Made in 3D-N" heading here
and in archive/architecture.md, moves them to 3d-decisions-done.md once the piece is done, gives memory one
line at most, and waits for the owner's approval to commit.

## Status

One line per piece: when, commit, walkthrough section. What each piece built: its commit and its section of
docs/learning/3d.html.

| Piece | State |
|---|---|
| 3D-0 design + walkthrough | done 2026-11-29, c6b0b1a; docs/learning/3d.html, docs/learning/phase-log.md "Phase 19" |
| 3D-1 VRAM plan | done 2026-11-29, ccce477; platform/vram_recipe.h |
| 3D-2 fixed-point 3D maths | done 2026-11-29, e1228b4; 3d.html 3b |
| 3D-3 textures for 3D | done 2026-11-29, 8ec9315; 3d.html 5b |
| 3D-4 geometry command lists | done 2026-11-30, 43d0643; 3d.html 5c |
| 3D-5 PC geometry engine | done 2026-11-30, 1a4db8d; 3d.html 5d |
| 3D-6 PC rendering engine | done 2026-11-30, b2cc8a8; 3d.html 5e |
| 3D-7 nodes | done 2026-12-01, ab7299c (merge 7d3b9b0); DS checked 2026-12-05; 3d.html 5f |
| 3D-8 2D through 3D | done 2026-12-02, ec660a1; 3d.html 5g |
| 3D-9 lights, materials, environment | done 2026-12-03, 622b1c6; 3d.html 5h |
| 3D-9b call lists | done 2026-12-03, 79892cf; DS checked 2026-12-05; 3d.html 5c "Call lists" |
| 3D-10 special passes | done 2026-12-05, 979c9e0; 3d.html 5i |
| 3D-11 model converter | done 2026-12-05, 6e47f85; DS checked; 3d.html 5j |
| 3D-12 editor 3D viewport | done 2026-12-05, b7344b7; 3d.html 5k |
| 3D-13 editor 3D editing | done 2026-12-05, 19171d9; 3d.html 5l |
| 3D-14 skeletal animation | done: part 1 77787e4, part 2 e64397f; owner checked (2026-12-09); 3d.html 5m |
| 3D-15 dual-screen 3D | done 2026-12-05; melonDS, PC and DSi checked; 3d.html 6 |
| 3D-16 capture tricks | done 2026-12-06: part 1 (render-to-texture, echo with 3D) PC and DS checked; part 2 (multipass) 686d198, examples/more_polygons_3d checked in melonDS, PC and DSi; 3d.html 6b; known issue below |
| 3D-19 3D collision and bodies | part 1 (casts, shapes, Area3D, StaticBody3D, RayCast3D, PhysicsServer3D) 2026-12-06, 8a212b9, PC tests only; part 2: CharacterBody3D and mesh shapes (converter, grid) done (PC tests, DS builds); editor drawing of shapes and the walking demo (examples/features_3d "walk") done 2026-12-06, owner checked; decisions in 3d-decisions-done.md |
| 3D-17 tests, culling, picking | part 1 (box-test culling, translucent order) 2026-12-06, 392a21e, PC tests; part 2 (rays, pickMesh, monitor culled row, DS overflow log, examples/features_3d "pick") 2026-12-06, c085d3e, pick demo checked by the owner; part 1 looked right on the DSi (owner); the walk scene's freeze found then is 3D-19's (known issues) |
| 3D-18 shadow volumes, effects nodes | done 2026-12-10; part 1 (ShadowVolume3D, material flag) 2026-12-06, b077fbd, examples/features_3d `walk` looked right on the DSi (owner); part 2: outline colours 368f7c3 (not seen yet), RearPlane3D 68a96cf, demo examples/features_3d `backdrop` be3f425, looked right (owner, 2026-12-10); 3d.html 5i |
| 3D-20 showcase | outline agreed 2026-12-09 (piece below); prerequisites 1 (fixed) and 3 (built) 2026-12-10; examples/recipe_tour works in melonDS (owner, 2026-12-10), DSi not yet; act 1 of the film built 2026-12-10 (examples/observatory); film dropped 2026-12-10 for a 3D platformer with baked-texture 3D (piece below); look test built 2026-12-10 (examples/hilltop, da6f75a), sky dome, path, moss and grass tufts added 2026-12-10 (PC seen); findings for future games in docs/baked-3d-art.md; first playable slice 2026-12-10 (scene `play`: walk, jump, fire burns brambles; the wizard model; the collision panic the owner hit fixed with a separate collision mesh); polish pass 2026-12-10 (owner: "looks good"); frame rate measured in melonDS 2026-12-11 (holds 60, step 1 below); a new game agreed 2026-12-11 (new project; the look test stays as a demo; vibrant cartoony look, free camera, spells on quick slots, occasional rune drawing on the bottom screen); R1 built 2026-12-12 on branch 3d20-wizard (examples/hedge_wizard: the clearing, the big-headed wizard, the sky, fog, motes; PC seen); seen by the owner 2026-12-12 (look ok; staff through the hat, head wobble, pale wizard, camera pulled in near the edge: fixed); a night set added (scene `mystic`); the hang casting into the burning thicket found and fixed (libnds' oamUpdate took DMA 3 from the 3D list: platform.cpp copySpriteTable), the fire now leaves the staff, the flare halved: the replay's worst second 0 dropped, slowest 12.7 ms (melonDS); R2 built 2026-12-12 on branch 3d20-r2-feel (Y swings the camera behind, a steeper view, a lighter, lower jump, Rise / Fall / Land); owner: "the feel is bang on"; R3 begun 2026-12-12 (camera and spells agreed, the story still open: see R3 below); the art workflow and kit 2026-12-12, 78d0e7a (examples/hedge_wizard/CLAUDE.md); next: R3's story |
| 3D-21 particles | decisions confirmed 2026-12-10 ("Made in 3D-21"); part 1 3143b06 (simulation, drawing); part 2 (Particles3D, the stage's pool, the renderer, effect files via dlscene `--effects-out`, monitor rows, examples/features_3d `sparks`, after `raw` in the Start cycle) works (owner, 2026-12-10); next: frame time and polygon counts on the DS (300 particles over the look test's ruin) |
| (all others) | not started |

Known issues, to fix before the release:
- **Fixed 2026-12-09 (d394b1e): examples/features_3d "walk" slowed down and froze on the DSi (found 2026-12-06, in 3D-17's check).** The picture
  freezes, with no panic, after a minute or less of turning and walking; the Wi-Fi log stops with it. Likely not
  3D-17: with the geometry tests switched off (its log: 0 test runs) it froze the same way (owner: frozen when
  the player reached the incline; the log stopped after about 20 s). The log
  (`build DEBUG=1 START_SCENE=walk`, `tools\dlsend build\ds-debug\cube.nds --watch`): `process` takes 13-15 ms
  standing still and 21-40 ms while moving (30 frames dropped a second), `render` 2.2 ms, about 200-230
  polygons, no 3D overflow, 46 lines ahead. Suspect (not measured inside): 3D-19's moveAndSlide against the
  level's mesh, on the slope (walking onto the incline froze it). Next: a PC test walking a capsule up that
  slope (moveAndSlide's loop ending, fixed-point steps that never shrink); log what process() does just before the freeze (the phase of moveAndSlide, triangles
  tested), melonDS first.
  **Slowness (2026-12-06, docs/walk-slowdown-findings.md):** mesh casts now skip triangles by box and plane,
  stop at a face the capsule lands on, and compile as ARM; standing, moveAndSlide went from 15.3 to 3.4
  ms in melonDS (60 fps). Not yet seen on the DSi; whether the freeze remains is not known. Next (decided
  2026-12-09): push-out collision for characters, under 1 ms a frame walking; plan in walk-slowdown-findings.md,
  "Decision"; the lean cast (`scratch/lean-cast`) is the fallback. Built 2026-12-09:
  melonDS walking 0.29 ms average, worst frame 0.57 ms (walk-slowdown-findings.md); DSi frame rate fine
  and no freeze on the incline (owner, 2026-12-09). **Fixed.**
- **Multipass seam line (3D-16 part 2).** In examples/more_polygons_3d, melonDS, the PC and the DSi show a dark line at x = 128
  for a moment as the spheres turn edge-on. PC captures (2026-12-06): column 128 darker than both neighbours on
  the shaded faces, the right half's colours well below the left's at the seam (row 57: 29,17,7 | 16,9,3).
  Cause not found: a flat-shaded test quad drawn whole and in halves matched within 1 step. Next check: render
  the real frame whole and in halves and compare columns 126-130.

## Decisions

Made (2026-11-29):
- Full 3D games, not only 2D drawn with 3D. 2D stays as it is; 3D is added beside it.
- Every hardware trick gets a node or property with a raw level beneath it (dual-screen 3D by
  capture alternation, render-to-texture, multipass, fog, toon, edge marking, shadow volumes, ...).
- A model **converter** (PC-side, in dlscene like art and maps) and a **3D viewport** in the editor.
- Vendoring established code is welcome (third_party/, licence, CREDITS.md entry). Code from projects
  we only *read* is never copied: we write our own, and CREDITS.md's "Referenced" section names the
  project and what was taken from it as an idea (e.g. Nitro Engine's dual-screen bank recipes).
- 2D drawn through 3D is chosen by the engine (automatic), with a per-node override, like bitmap
  sprites today. Phase 15's palette copies and bitmap sprites stay as the fallback (sub engine,
  3D busy).

- **PC renderer: our own, faithful where it matters, not bit-exact.** The reason is the editor's 3D
  viewport, which must draw scenes being edited in its own process (an emulator can't: it runs
  finished ROMs, and every accurate renderer is GPL). `run pc`, hot reload, tests and the monitor get
  it for free. Scope: the geometry engine exactly (fixed point: same counts, picking, tests); the
  rasterizer correct in what a person notices (coverage, all texture formats, depth, alpha test,
  translucency, fog, toon, edge marking); sub-pixel interpolation and AA coverage approximate; the
  per-line limit a monitor warning, not emulated. Checked against melonDS screenshots with a
  tolerance. Exact pixels and timing stay melonDS's and the DSi's job. Written from GBATEK.

- **Models: glTF 2.0** through cgltf (MIT, single header), vendored; OBJ only if nearly free. A model
  imports as an instanceable scene (Godot's way).
- **3D and 2D nodes in the same SceneTree** (Godot's way): a 3D scene may hold a 2D HUD; one tree
  per screen as today.
- **The 3D look is on `ScreenEnvironment`** (fog, edge colours, toon table, clear colour, rear plane):
  one 3D engine per screen, one environment node per screen; no `WorldEnvironment`.
- **Godot's units and axes**: right-handed, Y up, -Z forward, 1 unit = 1 metre, rotations shown in
  degrees. Matches the DS geometry engine. 3D-0 works out the range the hardware's 4.12 vertices allow
  (about +-8 units per model before its scale) and how meshes are scaled to fit.
- **3D physics: our own fixed-point bodies**, like phase 12 (no float library).
- Left to the pieces, the owner consulted only if something surprising comes up: skeletal animation
  (3D-14: DSMA's method, in 3d-decisions-done.md); the 4x4 texture encoder
  (3D-3: vendor one if its licence allows, check ptexconv; else our own).

Conventions later pieces rely on (each piece's full decisions, with their reasons: 3d-decisions-done.md):
- **Maths** (3D-2): `Basis` stored as columns, `toGx()` transposes; Euler angles are ints in binary radians,
  order YXZ; CPU-side products round, the PC geometry engine truncates like the hardware; nodes rebuild
  their basis from position / `EulerAngles` / scale, never accumulate turns; the tree walk is
  camera-relative, R^-1 (p - c).
- **Meshes and materials are resources** (3D-7, 3D-9): a `Mesh` is a closed block of packed commands in
  the ROM (+ counts, `scaleShift`, bounds; surfaces since 3D-11); vertices scaled by a power of two to fit
  under 8, the mesh's matrix scales back; `materials/NAME.material.json` -> generated materials.cpp,
  shared like Godot's resources. glTF models take the same forms.
- **VRAM** (3D-0, 3D-1): a recipe is data (nine bank settings); nothing names a bank outside
  platform/vram_recipe.h; R5-R7 (dual-screen) remap banks every frame as built-in behaviour.
- **Sending** (3D-4, 3D-9b): DMA channel 3 is shared by VRAM copies and the geometry list (sent from just
  before VBlank; copies wait for it); the list has its own buffer (`DL_GEOMETRY_WORDS`) in SceneStage;
  meshes go by call lists, one DMA per segment chained by the DMA 3 interrupt.
- **PC renderer** (3D-5, 3D-6, 3D-10): lives in platform/pc/ beside the display emulator, SDL-free;
  checked against melonDS screenshots with a tolerance; known differences listed in docs/learning/3d.html 5d.

### Made in 3D-20

- **Baked-texture models name their texture format in the model's import settings** (`"format3d"`, as art's):
  one setting for every texture of the model, since a Blender bake exports one or a few textures of one kind.
  The default stays chosen from the colours, which never picks Compressed4x4.

### Made in G4 (engine-gaps-plan.md)

- **An upper-body animation is a second AnimationPlayer with a `boneMask`**, not a layer index on one player:
  each keeps its own crossfade, queue and signals.
- **The masked bones are re-rooted at the mask's parent bone** (poses are model-space, so a plain swap would leave
  the torso still while the hips bob).
- **Markers live in the model's import settings**, in seconds: Blender's glTF exporter drops timeline markers.
- **`queue()` holds one animation**; a second replaces it.

### Made in 3D-21

- **Particle polygon IDs default to 48-63.** Sprite quads cycle 1-63 and translucent materials have their
  own IDs; a translucent particle vanishes over a translucent pixel of the same ID. The `///` doc says so.
- **Cutout particles get outlines when edge marking is on** (they are opaque polygons); documented, not
  worked around.
- **The ID range chooses the drawing** (found while building: POLYGON_ATTR, which holds both ID and alpha,
  only takes effect at BEGIN): one ID, overlaps don't build up, alphas rounded to 8 levels, at most 8
  BEGINs; a range, overlaps blend, one BEGIN per particle, 32 alpha levels. Words measured in the PC
  tests: about 16 a particle with one ID, 17.5 with a range.
- **A texture frame change needs no BEGIN** (the PC model latches TEXIMAGE_PARAM per polygon); not yet
  seen in melonDS or on the DSi.
- **A one-shot runs steady rates for one lifetime** (the longest of its layers'), bursts at its start: a
  one-frame one-shot left rate layers almost empty.
- **A tint multiplies**, so it can't whiten a blue layer: effects meant to be recoloured are made pale
  (water's droplets), and steam tints fire's light grey smoke rather than whitening droplets.
- **One texture per effect file** (its frames are its layers' frames); a PNG is one frame, frames need an
  Aseprite file.
- **Vertices are sent divided by 16** under a scale-by-16 position matrix: VTX_16 holds -8..8, particles
  reach 120 m; precision 4 mm.
- **Budgets at build time (G2):** a scene's 3D textures are placed by `texture_memory.h`'s own rules
  against its VRAM recipe, and one that doesn't fit fails the build; so does a collision mesh that can
  hand one body more than DL_NEAR_PIECES triangles. A scene past 90 % of 2048 polygons or 6144 vertices
  only warns (an upper bound: culling draws less).
- **A follow camera's spring arm is one ray and a margin** (G6, 2026-12-11): a swept sphere cost 1.1 ms a
  frame in the look test, the ray 0.23 ms; docs/learning/phase-log.md, "SpringArm3D".
- **A sky is pushed to the back of the depth range** (G7, 2026-12-11): the DS can't draw opaque polygons
  without writing depth, so a `Sky3D`'s meshes get a projection with z = w x 4095/4096; docs/learning/phase-log.md, "Sky3D".
- **Sprites in the world stand Upright by default, feet on the pivot** (G10, 2026-12-12): one quad each with
  its own translation matrix (pixel-exact edges); `pixelSize` metres per texel, `Camera3D::pixelSizeAt` for
  the exact value; the node's turn is the character's facing, mirrored to the camera; archive/architecture.md,
  "Sprite3D".

## Research (2026-11-29)

- **Nitro Engine** (github.com/AntonioND/nitro-engine; MIT, active, BlocksDS's maintainer): immediate
  mode; display lists by DMA; texture allocator over a chosen subset of A-D (4x4 format aware),
  palettes in E only; OBJ -> display list (`obj2dl`), MD5 -> DSMA skinning; three dual-screen 3D
  modes (`source/NEGeneral.c`: capture into C/D shown as a sub bitmap or bitmap-sprite grid; FB
  mode; HBlank DMA into bank I); fog, toon, edge, AA, rear plane, shadow volumes, touch picking.
  Worth: DSMA + tools (vendor); allocator logic, dual-screen recipes, picking (reference).
- **StarDust-DS** (github.com/Yackerw/StarDust-DS; MIT, devkitARM, 2025): takes all VRAM, mallocs
  in gameplay. Ideas only: multipass (left half, capture, right half: twice the polygons at 30 fps),
  hardware box-test culling, position-test sorting of translucent models.
- No permissive DS-accurate software 3D renderer is known.

## The hardware in brief (3D-0 writes the full page, docs/learning/3d.html)

- Geometry engine: matrix stacks (projection, position/vector with 31 slots, texture), 4 lights,
  commands written to a FIFO (DMA-able, packed 4 per word). Limits per frame: 2048 polygons, 6144
  vertices. Box test, position test, vector test.
- Rendering engine: per-scanline, no framebuffer; output is main BG0 (one layer, one priority).
  Z- or W-buffer, translucency (31 levels, manual or auto sort), alpha test, toon/highlight, edge
  marking (8 colours by polygon ID), fog (32 steps), antialias, rear plane (colour or bitmap from
  slots 2/3), shadow volumes. A per-line fill limit.
- Textures in banks A-D (up to 512 KB), texture palettes in E / F / G (up to 96 KB); 7 formats,
  power-of-two sizes 8..1024. Today A-D all serve 2D (A main sprites, B main BG, C sub BG,
  D sub sprites), so 3D needs a whole-console bank plan.
- Display capture: main engine output (or 3D alone) into one of A-D, 128 KB; the basis of
  dual-screen 3D, render-to-texture, multipass and our `echo`.

## Pieces

Each: goal, depends on, read first, build, done when. Sizes are one session unless noted.

### 3D-0 Design and walkthrough (no engine code)
- Read: this file; docs/learning/screen-plan.html; docs/learning/phase-log.md "Phase 15" (screen plan, bitmaps).
- Build: docs/learning/3d.html (interactive: geometry pipeline, VRAM banks per recipe, capture alternation
  timeline, limits); docs/learning/phase-log.md "Phase 19: 3D" with this file's decisions (and a one-line
  statement of what the PC host is for: faithful enough to decide on, not exact); the bank
  recipes table (2D only = today; 3D one screen; 3D both screens by capture, NE's three variants;
  multipass; rear-plane bitmap) with what each costs 2D.
- Done when: the owner has approved the decisions and recipes.

### 3D-1 The console's VRAM plan
- Depends: 3D-0. Read: platform/screen_plan.h/.cpp, platform/nds/platform.cpp (bank setup),
  render/textures/screen_plan_change.*, platform/pc/ds_display/display_emulator.h.
- Build: the screen plan grows a whole-console part: a `3D` role for main BG0, the chosen recipe,
  bank assignments (A-I) derived from it; layoutVram per engine from the banks it got; the DS applies
  it; DisplayState/the emulator know where things live. Nothing names a bank any more: every user
  of VRAM reads the assignment. Built-in fixed recipes R0-R3 plus a game's own (`"recipe": {...}`
  with nine bank settings), validated with reasons. Switching recipe under a transition re-uploads
  sprites, palettes and (later) textures, extending setScreenPlan. project.json / scene format bump;
  editor's plan UI shows the recipe.
- Shape (owner, 2026-11-29: generic where possible, concerns kept apart, no jumble):
  - One plain-C++ owner of the assignment (platform, tested on the PC): the bank settings as data, `validate()`
    with reasons, and a query API in the users' terms ("main sprite memory: where, how big", "texture slots",
    "texture palette slots"). No bank letters outside it.
  - Recipes are tables beside it; a game's own goes through the same validation. Nothing special-cases a recipe.
  - Users ask the query API: layoutVram, sprite allocators, palette copies, the echo, the PC emulator. Each keeps
    its own job; none learns about the others or about recipes.
  - Applying it to registers is DS-only (platform/nds), one function; the PC reads the same data.
  - The per-frame dual-screen behaviours (3D-15) come later as their own classes using the same API, not as
    branches inside these.
- Done when: tests for every recipe's layout and for refused custom recipes; all examples unchanged on DS
  and PC (2D-only recipe).

### 3D-2 Fixed-point 3D maths
- Read: core/math/ (fixed.h, vector2, transform2d), docs/cpp-reference.html entries list.
- Build: `Vector3`, `Basis`, `Transform3D`, `Quaternion` (Godot names and API), `Projection`,
  `AABB`, `Plane`; conversion to the hardware's 4x3 / 4x4 fx12 matrices; frustum planes. Tests.
- Done when: tests incl. compile-time ones; no float.

### 3D-3 Textures for 3D
- Depends: 3D-1. Read: render/textures/texture.h, duality/asset_pipeline art converter (dlscene --art-out), Nitro
  Engine's NEAlloc.c / NETexture.c as reference only.
- Build: a texture/palette VRAM allocator over the banks the plan gives (fixed pool, 4x4 rule:
  index data in slot 1); the art converter emits 3D formats (A3I5/A5I3 for translucency, 4/16/256
  colour, direct, 4x4) with power-of-two padding; import setting `"use": "3d"` or automatic by use.
  Asset report shows the 3D cost. Tests.
- Done when: tests for allocation, fragmentation, formats; converter output checked bit for bit.

### 3D-4 Geometry command lists on the DS
- Depends: 3D-1, 3D-2. Read: platform/display_state.h, platform/nds/platform.cpp (VBlank, DMA
  channels in use).
- Build: `GeometryList` (packed commands, built in frame memory), a raw `Gx` level; DMA submission
  to the FIFO, swap buffers, sort/depth mode, polygon/vertex counters into the resource monitor.
  A hand-coded spinning cube (test example `examples/features_3d`, code only).
- Done when: the cube in melonDS (owner checks); counters in the monitor; DMA channel use documented.

### 3D-5 PC renderer 1: the geometry engine (large: may take two sessions)
- Depends: 3D-4. Read: platform/pc/ds_display/display_emulator.*, GBATEK 3D sections.
- Build: the PC consumes the same command list, modelled exactly (fixed point, the hardware's
  precision): matrix stacks, transforms, clipping, lighting, texture coordinate transforms,
  box/position tests -> the polygon list the renderer will fill; the same counts as the DS.
- Done when: tests against hand-worked results (clipping, lighting, packed commands).

### 3D-6 PC renderer 2: the rendering engine
- Depends: 3D-5, 3D-3. Build (scope: Decisions, "PC renderer"): polygon coverage by the hardware's
  rules, all 7 texture formats, Z/W depth, translucency and sorting, alpha test; interpolation
  precision approximate; per-line overflow counted and warned, not emulated; output as BG0 in the display emulator (blending with
  2D like the DS). The cube in `run pc`.
- Done when: the cube matches a melonDS screenshot within tolerance (pixel test from a saved
  reference); editor canvas still works.

### 3D-7 Nodes: Node3D, Camera3D, MeshInstance3D
- Depends: 3D-6. Read: nodes/object (registry, DL_TYPE), nodes/2d/canvas/node2d.*, nodes/servers/renderer,
  docs/learning/scenes.html.
- Rule (3D-2): camera-relative rendering, R^-1 (p - c) (Decisions); bases rebuilt from position /
  rotation / scale, never accumulated.
- Build: registry property types (Vector3, Basis/rotation, Transform3D); `Node3D` (transform,
  visible, inherited), `Camera3D` (fov / ortho, near, far, current), `MeshInstance3D` with built-in
  primitive meshes generated at build (Box, Plane, Sphere, Cylinder); the 3D renderer walks the tree
  and builds the GeometryList; scene format bump; examples/features_3d as a scene file.
- Done when: the cube scene on DS and PC; tests for transforms and tree walk.

### 3D-8 2D drawn through 3D
- Depends: 3D-6 (3D-7 not needed). Read: nodes/servers/renderer, render/2d/palette_tints.h,
  render/2d/bitmap_sprites.h, docs/learning/phase-log.md "Phase 15".
- Build: on a screen with the 3D role, drawn 2D nodes may become quads (automatic when OAM can't do
  it: tint, own alpha, size >64, own rotation, more than 128; per-node `drawAs`: Auto / Sprite /
  Quad); real `modulate` incl. overbright via vertex colour/highlight; z-order rules (3D is one BG
  priority); monitor shows which nodes became quads and why.
- Done when: showcase vignette: 300 tinted, rotating, translucent sprites at 60 fps on DS.

### 3D-9 Lights, materials, environment
- Depends: 3D-7. Build: `DirectionalLight3D` (up to 4, the hardware's), `StandardMaterial3D` subset
  (albedo colour/texture, vertex colours, transparency, shading Lambert/Toon/Highlight/Unshaded,
  cull mode, polygon ID, fog on/off, depth test equal); fog, edge colours, toon table, clear colour
  and rear plane on `ScreenEnvironment` (or a `WorldEnvironment`: decide).
- Done when: a lit, textured, fogged scene on DS and PC; PC renderer supports these (toon, fog,
  edge, AA may spill into 3D-10).

### 3D-9b Call lists: meshes sent from where they are (agreed 2026-12-03)
- Why: meshes are copied into the frame's list (3D-7's `appendPacked`); with 3D-9's texture coordinates the sphere is
  2284 words, so the 8192-word list holds about a quarter of the hardware's 6144 vertices, and the copy costs CPU time
  every frame. The usual DS way (libnds's `glCallList`) sends a prepared list by DMA straight from its own memory.
- Depends: 3D-9. Read: platform/three_d/geometry_list.h, platform/nds/platform.cpp (sendGeometry, DMA channel 3),
  platform/pc/ds_display/geometry_engine.h, platform/pc/ds_display/display_emulator.cpp (runGeometry), the monitor's list counters.
- Build: the list records a mesh as a reference (address, word count, its polygons / vertices), not a copy; the frame
  goes out as segments in order (own words, a mesh's words, own words, ...): on the DS one FIFO DMA per segment on
  channel 3, the CPU starting each when the last ends (it already waits during the send); on the PC the geometry
  engine runs the segments in order. Rules: mesh words in main RAM (ROM data is), never DTCM; a mesh written at run
  time flushed first (`DC_FlushRange`). Counters: list words (own) and words sent (with meshes). Built-in meshes as
  strips (shared vertices: about half the sphere). Remove the cube example's `DL_GEOMETRY_WORDS=16384`.
- Done when: the garden and Swarm on DS and PC with the default list; tests for segments (PC engine sees the same
  commands as a copied list) and the counters; time the send on a DS.

### 3D-10 PC renderer 3: the special passes
- Depends: 3D-6. Build: toon/highlight, edge marking, fog, antialias, rear plane (colour, bitmap +
  depth), shadow volumes. AA edge coverage approximate. Reference screenshots from melonDS per pass,
  compared with a tolerance.
- Done when: pixel tests per pass.

### 3D-11 Model converter
- Depends: 3D-7, 3D-3. Build: vendor cgltf; dlscene reads `models/NAME.glb|gltf` -> mesh resource
  (packed display lists per material, textures through the art path, materials), import settings
  (scale, axis, flat/smooth, which nodes), DS cost report (polygons, vertices, VRAM); `Mesh`
  property type; a glTF scene imports as an instanceable scene (Godot's way). Errors with reasons.
- Done when: a Blender-exported model on DS and PC; converter tests.

### 3D-12 Editor: the 3D viewport
- Depends: 3D-7 (3D-11 helps). Read: editor/canvas/ (PreviewScene, preview_platform), editor-plan.md.
- Build: a 3D view in the canvas (the PC renderer at DS size, scaled; plus an editor-only free
  camera at higher resolution if the renderer allows), orbit/fly navigation, selection by picking,
  "view through Camera3D", grid and axes.
- Done when: the cube scene browsed and selected in the editor.

### 3D-13 Editor: 3D editing
- Depends: 3D-12. Build: translate/rotate/scale gizmos in 3D, snapping; inspector for Vector3 /
  rotation (degrees); models in the FileSystem (preview, cost facts), drag a model into the scene;
  light/camera gizmos.
- Done when: a small level built in the editor without hand JSON.

### 3D-14 Skeletal animation
- Depends: 3D-11. Read: DSMA (github.com/AntonioND/dsma-library, library/dsma.c: the method, not
  copied; see Decisions).
- Part 1: data (`Skin` on a Mesh: bone names, slots; `Animation`: frames of model-space bone poses),
  pose maths (core/math, tested), `Skeleton3D` (pose, bone matrices into the list), `AnimationPlayer`
  (play, stop, speed, loop), renderer draws skinned surfaces; converter: glTF skins (inverse bind
  applied per vertex, vertices grouped by bone with restores) and animations (resampled); the
  model's scene gets the Skeleton3D and AnimationPlayer; a walking character made by a Blender
  script, examples/features_3d `walker` scene. Done when: it walks on the PC host (owner: DS).
- Part 2: crossfade (play with a blend time, two animations blended), `animationFinished` /
  `animationStarted` signals, `BoneAttachment3D`; editor: animations listed in the inspector,
  preview in the 3D view; docs/learning/3d.html section, cpp-reference, archive/architecture.md.
- Done when: an animated character walks on DS and PC.

### 3D-15 Dual-screen 3D by capture
- Depends: 3D-1, 3D-10. Read: nodes/tree SceneStage, Nitro Engine's NEGeneral.c dual-3D (reference).
- Build: recipes as plan choices: alternate frames (30 fps each) with the other screen shown from
  the capture as a bitmap layer, a bitmap-sprite grid, or HBlank DMA into bank I (keeps 2D on both
  engines); one 3D scene per screen via the two SceneTrees; transitions and echo still work; PC
  emulates the alternation.
- Done when: two 3D scenes, one per screen, on DS (owner) and PC.

### 3D-16 Capture tricks
- Depends: 3D-15. Build: render-to-texture (`SubViewport` + `ViewportTexture`: a 3D or composited
  frame captured into a bank, used as a texture next frame), multipass (twice the polygons at 30 fps),
  motion blur via capture blend; their bank costs in the plan.
- Done when: a TV-screen-in-the-scene demo and a multipass demo.

Made in 3D-16 (2026-12-06, owner):
- **Two parts.** Part 1: render-to-texture (`SubViewport` + `ViewportTexture`, the TV demo) and motion blur.
  Part 2: multipass, after a raw-libnds probe in hardware_probes/ settles how the two half-pictures join
  (capturing the whole screen takes the HUD with it; blending the 3D layer with the old picture adds the two;
  the rear plane leaves stale pixels).
- **SubViewport update modes: Always and Once.** Always: the viewport's camera takes every other frame (scene
  and texture 30 fps each; the scene's screen shows its last picture from a capture on the viewport's
  frames). Once: one frame, then the texture stays; the game asks again to refresh it.
- **Motion blur is the echo** (`ScreenEffects.echo`) made to work with 3D: the whole screen, HUD included,
  one capture bank. No new property.
- A viewport and dual-screen 3D (`"3DDual"`) both need banks B and C: refused together, with a reason.

Made in 3D-16 part 2 (2026-12-06, owner; probe `hardware_probes/multipass/`, DSi and melonDS):
- **The probe's findings.** StarDust-DS's join works: left half (viewport 0..127, capture the 3D alone),
  then right half (viewport 128..255, capture blends the 3D with the same bank at 16/16); the halves don't
  overlap, so the sum is the picture, and the HUD is never captured. Each half took 1281 of 2561 polygons
  (one pass: over 2048, rows dropped; the counter reads past 2048). Measured: the left pass also draws
  x = 128 (DSi and melonDS both read B90E, both halves added), so the CPU clears column 128 of the left
  capture in VBlank (192 writes). Remaining: edges crossing the middle bend by about 1 px (the clip vertex at
  the seam lands on a whole pixel); accepted, documented as a limit. melonDS matches the DSi here.
- **Switched on by the recipe `"3DMultipass"` alone** (R8), like `"3DDual"`: no node, no property.
- **Banks R8:** A textures, B main BG, C and D capture banks taking turns as main BG2 (0x06020000), E main
  sprites, F their extended palettes, G texture palettes, H + I sub BG. Refused with `"3DDual"`,
  `"3DViewport"` and the echo, with a reason.
- **One 3D picture per two frames from one state:** the frame's command list is built once and sent twice,
  each half's projection derived from the `Camera3D`'s (clip x' = 2x + w or 2x - w: exact in fixed point).
  Game code and the HUD stay at 60 fps; the 3D picture shows about 2 frames later than one pass.
- **CPU cost:** every polygon is sent and transformed twice; skipping objects inside one half waits for
  3D-17's box-test culling. Until then multipass doubles the budget, not the send speed.
- **PC and editor:** the PC display model learns capture blending, so `run pc` runs both passes; the
  editor's 3D viewport draws one pass.
- **Done when:** a multipass demo with more than 2048 polygons on screen, checked in melonDS and the PC
  host first, then once by the owner on the DSi.

### 3D-17 Tests, culling, picking
- Depends: 3D-7. Build: hardware box-test culling per MeshInstance3D (automatic), position test,
  `Camera3D.projectRayOrigin/Normal` + touch picking (pick matrix + counters), depth sort of
  translucent models; budget warnings (polygons, vertices, per-line limit) in the monitor and the
  configuration warnings.
- Done when: tests (PC side) and a picking demo.
- Agreed 2026-12-06: the CPU sends box and position tests straight to the geometry engine during the
  frame (it is idle between VBlank and the list's send); one platform call runs a short test list, the PC
  host through its geometry engine model. Picking: `projectRayOrigin/Normal` + a pick call that box-tests
  meshes' bounds with a pick matrix and orders hits by a position test; precise picking is a 3D-19
  raycast. Not the counters method (it needs the CPU feeding the FIFO in step, and costs a frame).
  Translucent meshes after opaque ones, back to front, manual sorting on while any are drawn.
  Part 1: the test call, culling, translucent sort, tests. Part 2: rays, picking, budget warnings, demo.
- Made in 3D-17 part 2 (2026-12-06, owner): the game calls `Camera3D::pickMesh(point, layers)`, the nearest
  hit only, 5 x 5 pixels of stylus slack. Budget warnings: a "3D meshes culled" monitor row and a DS log
  line on DISP3DCNT's overflow / underflow flags; no configuration warnings; the per-line row keeps no
  threshold until O-8's DSi measurement.

### 3D-18 Shadow volumes and special effects nodes
- Depends: 3D-10. Build: shadow volume support (a node or a material flag + polygon ID rules), edge
  marking per ID, rear-plane bitmap/depth as a node; documented recipes.
- Done when: a character casting a shadow volume on DS and PC.
- Decisions: 3d-decisions-done.md, "Made in 3D-18".

### 3D-19 3D collision and bodies (two sessions)
- Depends: 3D-2, 3D-7. Read: docs/learning/phase-log.md "Phase 12", nodes/2d/physics, core/math/sweep.*.
- Build: fixed-point shapes (sphere, box, capsule, convex, mesh from a model), `Area3D`,
  `StaticBody3D`, `CharacterBody3D` (moveAndSlide, floor), `RayCast3D`, queries in PhysicsServer.
- Done when: tests; a character walking on an imported level.

### 3D-20 Showcase and a small 3D game
- Depends: most. Build: 3D vignettes in examples/showcase (one per trick) and a small game.
- Done when: played on DS by the owner.

Changed 2026-12-10 (owner), replacing the film below: **a small 3D exploration platformer, with baked-texture
3D, its models made by better Blender scripts.**
- **Why:** act 1 of the film (below) looked dated to the owner: blocky typed-in boxes, flat colours, light
  only at vertices (gradients step and zigzag). The DS's limit is 2048 triangles and 256 x 192 pixels; the
  look comes from art made offline.
- **The look:** real-time 3D with a free camera, textured with light, shadow and detail baked by Blender's
  path tracer (Cycles) and reduced to DS palettes. Limits: texture memory (128 KB with recipe `3D`, 256 KB
  with `3DBigTextures`, 512 KB with `3DAllVram`; less with capture recipes) and 2048 triangles a frame.
- **Models:** generated by Blender scripts only (no third-party assets, no hand modelling): bevels,
  subdivision, geometry nodes, wear and detail baked into the textures.
- **The game:** a character runs and jumps through a few areas (CharacterBody3D, 3D-19); the bottom screen
  free for a map, HUD or touch. Setting (owner, 2026-12-10, replacing a clockwork-tower climb agreed earlier
  that day): a wizard in ruins, with spells combined from elements (below); its areas not yet agreed. The look
  test is a stone ruin ledge in `examples/hilltop`; `examples/observatory` (act 1) is kept for reference only.
- **First step (proposed): a look test.** One small area, baked by Cycles into textures, in melonDS and on
  the DSi: is it nicer, and what does it cost (texture KB, triangles, frame time)? The pipeline it needs:
  UV unwrap for the bake (Blender's lightmap pack), bake, scale down and reduce to a DS format (3D-3's
  converter), checked by eye against the Cycles render.
- The vignettes in examples/showcase (one small scene per trick, for the docs) still stand.
- **Look test, built 2026-12-10 (owner chose: stone ruin ledge; Compressed4x4 under `3DBigTextures`).**
  `examples/hilltop`: `models/ruin_blender.py` builds a ruin about 8 x 8 m (bevelled, noise-roughened blocks,
  a broken arch, a column, floating stones, rubble on grass), joins it into one object, smart-UV-projects it
  into one 512 x 512 image (islands 8 texels apart, so no 4x4 block spans two), bakes Cycles' combined
  light without glossy (256 samples, about 30 s on the CPU) and exports it with one unlit, back-culled
  material. It also writes `ruin_baked.png` and `ruin_cycles.png` (Cycles' render from the starting view,
  for comparing). Cost: 1582 polygons, 3332 vertices, 54.5 KB of commands, 96 KB of texture + 4 KB of
  palettes. Engine change: the model import setting `"format3d"` (every texture of the model), test in
  `model_png_textures_resampled_and_jpeg_refused`. Scene `look`: D-pad turns, L / R distance, Select frame
  times (source/view_rig.h). Seen on the PC host (one capture): the bake shows; the grass is coarse close up
  (it has the same texels per square metre as the stone). To judge: the look in melonDS and on the DSi, the
  frame time (Select), Compressed4x4's blocks against `ruin_baked.png`. Then: the game's setting and areas.
- **Owner's view of the look test (2026-12-10): "quite cool".** The sky and the ground lack detail. Next for
  it: a 360-degree sky panorama rendered by Cycles (sky, clouds, far hills or ruins) on a 2D layer behind the
  3D (the clear colour stays transparent), scrolled with the camera's turn and tilt: no polygons, no texture
  memory. The ground: content, not texels (a grass texel already covers about a screen pixel at the starting
  view): grass tufts and flowers as cut-out cards, pebbles, roots, a dirt path to the steps, moss where stone
  meets grass, sharper fine detail; its own 512 x 512 texture only if close views stay coarse.
- **Look test, second round (2026-12-10).** Sky: a dome of 128 polygons following the camera's position,
  showing a Cycles panorama (1024 x 256, Compressed4x4, 96 KB) of the hilltop's valley, hills, far towers
  and clouds (`models/sky_blender.py`; then `source/sky_follow.h`, now a `Sky3D`). The 2D layer route didn't fit (1440 pixels a
  turn against 1023 tiles or 256 x 256). Ground: a dirt path with pebbles, moss, finer grass in the bake;
  36 grass tufts as cut-out cards with baked vertex light, a model of their own (`tufts.glb`, Palette16).
  Bevels cut to one segment to pay for them. Frame: 1598 polygons, 3428 vertices, 196 KB of texture.
  Found: Compressed4x4 texels need slot 0, so `3DBigTextures` holds 128 KB of them; texture overflow is
  found only at run time. Every finding is in docs/baked-3d-art.md.
- **First playable slice (2026-12-10), scene `play` in examples/hilltop (the start scene; `run look` for the
  view).** The ruin is solid (its mesh exported as "Ruin-col"). `WizardPlayer`: the D-pad walks relative to the
  camera and turns the wizard to face its way, B jumps (0.7 m), A held sprays fire (`effects/spell_fire`);
  `CameraRig` follows with easing, L / R turn it. `Bramble`: brambles (`models/brambles_blender.py`, cut-out cards)
  block the steps until 45 frames of fire within 2.5 m and about 45 degrees of forwards; then they flare (the
  `fire` effect), vanish and free their body. The ledge (1.2 m) is reachable only by the steps. The first
  build stopped on the owner's first step ("more than 48 triangles near one body": the bevelled drawn mesh
  was the collision mesh); the ruin now exports a plain "Ruin-colonly" (260 triangles, the steps a ramp),
  checked by the script to stay under 48 everywhere. The wizard (owner: a young apprentice in purple, about 1.3 m
  tall (the model scaled 0.82 in the scene), lit by the scene's sun): `models/wizard_blender.py`, 248 triangles, ten bones, Idle / Walk / Jump / Cast. Frame:
  about 1860 polygons before particles (ruin 1324, wizard 248, tufts 144, sky 128), close to the 2048
  limit: the level's budget must shrink before more is added. Known: the
  camera starts beyond the ground's edge, so the near land of the panorama fills the bottom of the view.
- **Polish pass (2026-12-10; the owner found the slice clunky against polished DS games).** A shadow volume
  under the wizard; the DS's edge antialiasing; a calm camera (owner: the first try, leading ahead and swinging
  in behind on its own, was glitchy and restless; now it follows, slower up and down, and turns only with
  L / R, easing); dust while running, a puff and a squash on landing, a stretch on
  take-off; jumps forgiving (6 frames after leaving an edge, 6 before landing) and shorter when B is let go;
  animations sampled 30 times a second; the walk played at the speed the wizard moves
  (`strideLength` 1 m a cycle; walking 2.1 m/s) with footsteps on its foot strikes (owner: steps timed by
  distance didn't match the walk); sounds synthesised by `sounds/make_sounds.py` (step, jump, land,
  cast, a fire loop, the brambles burning). Casting roots the wizard (the D-pad turns it slowly to aim; no
  jumping) and its held stance barely moves (owner: it wobbled too much). Owner, 2026-12-10: "looks good".
  Not yet measured: the frame rate (Select).
- **Next steps for the game (written 2026-12-10, in this order):**
  1. **Measure the frame rate** of `play` in melonDS (Select: frame times) while walking and casting near
     the brambles. If it doesn't hold 60, decide with the owner: a steady 30, or cut the level's polygons
     (engine-gaps-plan.md G1, quads, may already have landed: rebuild the models and record the new counts).
     **Measured 2026-12-11 in melonDS (G1's quads in: about 1264 polygons before particles):** standing,
     0 dropped, mean 6.1 ms, slowest 6.5 ms (render 3.2, propagate 1.2, process 1.1), 3D send 1.8 ms. The
     worst second of `replays/walk_up_the_steps.txt` (walk, burn the brambles, climb; `build REPLAY=`,
     G3b): 0 dropped, mean 9.8 ms, slowest 10.5 ms (render 6.8: the fire's particles; propagate 1.7,
     process 1.2), 3D send 1.6 ms. It holds 60 with about 6 ms to spare. The DS replay first ended on the
     grass: the wizard slid on slopes standing still (owner). Fixed: on a floor, CharacterBody3D's
     `floorStopOnSlope` ends the down part of the velocity instead of sliding it, and the wizard's easing
     stops below 1 mm a frame; the script's line-up step was shortened for the new path. Since then the DS
     replay ends on the ledge, as the PC's does (one capture, 0 dropped).
  Steps 2 to 4 (the design in words, the combination mechanic, the first area) are replaced by "The new
  game" below.
- **The new game (agreed with the owner 2026-12-11; the plan for the next sessions).**
  - **Why:** the look test proved the pipeline (baked light, 60 fps, the wizard, fire) but its look is
    realistic stone. The owner wants the game **vibrant, mystical and cartoony**. Two bottom-screen ideas
    were tried in words and dropped: the ground beneath the wizard as a 2D cross-section, and the shadow
    world (an interactive mock-up, artifact "The shadow below"). Neither felt right.
  - **Decided:** this is **a new game**, not a restyle of the look test: `examples/hilltop` stays as it is,
    a demo and reference, and the game starts afresh in a new project, `examples/hedge_wizard` (working name),
    taking from the look test only what fits. Spells are cast with **buttons**, from **quick slots** (owner:
    a few spells assigned to buttons, others swapped in). The bottom screen is ordinary most of
    the time (map, what the wizard carries) and becomes **a rune-drawing moment now and then**, used as
    Zelda's ocarina is: to strengthen spells, or for particular puzzles. It must be more than drawing a
    symbol to match a template (open question 2).
  - **The look, from the owner's reference pictures (screenshots of a commercial game; described here, not
    stored):** a small, big-headed hero; chunky, simplified shapes (rock as a few big faceted columns,
    grass-topped ledges with jagged overhanging grass edges, foliage as clumps of large leaves, thick grass
    tufts); saturated colour, warm in the light and cool blue-green in the shade; haze in the distance;
    diorama-like levels seen from a three-quarter view above; glowing motes. On the DS: proportions, shapes,
    palette, baked warm and cool light, fog and the camera carry over; bloom, soft shadows, depth of field
    and dense foliage don't (a glow can be faked in a few places with translucent quads).
  - **Open questions:**
    1. **The camera:** the owner prefers the **free camera the player turns** (a fixed view feels rigid), but
       it costs two buttons (L / R), so the gameplay's needs decide in the end (R3). Owner's idea
       (2026-12-12, after R2): drop L / R and keep Y's snap behind. Proposed with it, to settle in R3: Y
       tapped snaps behind, Y held with Left / Right turns the camera in 45-degree steps (looking round
       stays, no extra buttons; the R2 easing to a yaw does it). That frees L, R and X for quick slots or a
       held lock-on / aim.
    2. **The rune drawing (R3).** It has to be fun and exciting, not just matching a drawn symbol: to be
       worked out together. Ideas to start from, none agreed: *drawn over the world* (the bottom
       screen shows the scene and the rune is a gesture around what it acts on, such as a loop round three
       stones lifts them together, a stroke along a stream freezes that stretch); *star runes* (the bottom
       screen shows the sky above the area and runes are constellations you join; the sky differs by place
       and time, so a rune's shape is found in the world); *unfinished runes* (runes carved in the level are
       broken, and the stroke you add, its length and direction, sets what they do); *how it's drawn*
       (speed, size and smoothness set strength and reach).
    3. **The spells (R3):** which spells, how many quick slots and on which buttons, how they're swapped,
       whether spells combine.
  - **Steps, one per session:**
    - **R1 The new game's look.** New project `examples/hedge_wizard`; game code copied from the look test where it fits
      (player, camera rig, brambles). A big-headed wizard about 1 m tall (new Blender script, under 250
      triangles, bright robe, glowing staff tip); a small diorama clearing in the reference style
      (faceted rock columns, grass-topped ledges with jagged grass edges, stone steps, leaf clumps and
      vines as cards, a few glowing motes); the bake in saturated warm key and cool fill, colour ramps
      rather than noisy detail; DS fog; the free camera. Measure with `build REPLAY=` (G3b) on a
      recorded walk. Done when the owner has compared it with the references in melonDS, and its
      polygons, texture memory and worst frame are recorded in docs/baked-3d-art.md (a new section for
      the stylized look).
    - **R2 Feel:** the free camera, the wizard's movement and
      animations at the new proportions.
      **Built 2026-12-12 (owner chose four of eight proposals; branch `3d20-r2-feel`).** Camera: a steeper
      three-quarter view (arm 32 degrees down, 3.3 m), and Y swings it round behind the wizard (aimed at the
      way the wizard faced at the press; L / R take over). Jump: lower (0.7 m, `jumpSpeed` 0.088; 0.89 m was too high, owner) and falling
      faster than it rises (`fallGravity` 1.6 times `gravity`) with gravity halved below 2 cm a frame,
      a short hang at the top. Animations: the one jump pose split into Rise and Fall (blended over 0.3 s
      at the top) and Land, a third-of-a-second crouch after a fall of more than 0.04 m a frame, cut short
      by walking. Air poses wait 3 frames off the floor, so steps down don't flicker them. Engine fix
      found on the way: a crossfade into a play-once animation shorter than the blend froze part way when
      the animation ended (test `animation_player_blend_outlasts_a_short_animation_that_ends`). Proposed
      and not chosen: zoom steps on X, a look-ahead, a run, a quick turn-around. Owner, 2026-12-12: "the feel is bang on"
      (the jump then lowered).
    - **R3 Design in words, no building:** the rune drawing, the spells and quick slots, the camera's
      buttons, the game's shape (areas, puzzles or enemies, what ends an area). One page here.
      **Begun 2026-12-12. Agreed:**
      - *Camera:* Y tapped swings the camera behind; Y held with Left / Right turns it in 45-degree steps (the
        wizard stands still while Y is held). L, R and X are freed.
      - *Spells:* four in the game, one learned per area, each a verb that changes the level: Fire (burns
        brambles, lights braziers, melts ice), Frost (freezes water into platforms, puts out fire), Gust
        (pushes, turns windmills, carries fire or snow), Lift (raises stones into steps or bridges). Two quick
        slots on A and X, swapped by tapping the spell icons on the bottom screen. L held: lock-on and aim.
        Spells combine in the world by per-object rules (gust spreads fire, frost freezes water), not in the hand.
      - *The game's shape:* split as Ocarina of Time is: an overworld hub, then places with puzzles, enemies
        and an end guardian. Owner: a small, tight story that sets up the world meaningfully, artistic and
        touching; not a generic adventure.

      **Rejected:** runes drawn on the area's map (a loop or stroke on the map choosing what a spell acts on).

      **Still to decide (a new session; the owner has a plan for the story):** the story, and from it the
      rune drawing and the enemies. Proposed and not agreed: "The Starkeeper" (the apprentice of a
      valley's old Starkeeper, who draws the dead into the sky as constellations, must redraw the faded
      ones; each area is one person's place and gives one spell; the last constellation is the Keeper),
      constellations as the rune drawing (the shape found in the world, then joined on the bottom screen's
      night sky; learned ones work like Ocarina's songs), and guardians that are calmed, not killed. Start
      from the owner's plan, not from this proposal.
    - **R4 Build the rune-drawing moment** and one puzzle that needs it.
    - **R5 The first real area.**
  - Engine pieces that may help (docs/engine-gaps-plan.md, each in its own worktree): G4 (animation layers),
    G5 (groups), G6 (a camera that stays out of walls, if the camera follows), G7 (a sky node).
- **The game's direction (owner, 2026-12-10): a wizard in ruins, with spells combined from elements**
  (the idea of Magicka's and Noita's systems, our own design). Drawing runes is out as the way to cast (it gets
  old). Not yet agreed: the elements and forms, the controls, the areas. Proposed: a following camera
  (shoulder buttons turn it), spells cast with a button, the bottom screen for the spellbook and map; spells that
  change the level (lift stones, light dark rooms by swapping two bakes, freeze water, gusts). Elements meet by
  rules (water puts out fire), not by a per-pixel simulation like Noita's: the DS can't afford it beside 3D.
  Their effects need composable particles: 3D-21. Budget guess: about 1300-1500 polygons for the level,
  300-400 for effects.

Agreed 2026-12-09 (owner), superseded above:
- **The headline is a film on rails, about 3 minutes: a clockwork observatory in five acts.** The vignettes
  stay beside it, one small scene per trick, for the docs. Small touches the viewer may try (pick, microphone);
  the bottom screen's caption names each act's trick and its cost (polygons, ms).
- **One recipe per act, set in the scene.** The capture recipes refuse each other because the DS has one capture
  per frame and four A-D banks; combining them would halve frame rates, so the acts are separate scenes.

| Act | Picture | Recipe | Features | Polygon target |
|---|---|---|---|---|
| 1 The tower | camera rises through a clock tower spanning both screens, gear room below, dome above | `3DDual` | fog, streamed music | 1800 per screen |
| 2 The automaton | a wind-up figure tends the mechanism; a swinging lantern casts its shadow; painted night sky behind | R4 (rear plane) | skeletal animation, toon, edge marking, `ShadowVolume3D` | 1500 (volumes counted) |
| 3 The mirrors | two facing brass mirrors show each other, a tunnel of reflections; a telescope eyepiece shows the sky live | `3DViewport` | render-to-texture with feedback | 2048 per frame each |
| 4 The great mechanism | the camera dives through thousands of interlocking gears; then they spin up and the camera whips round, blurred | `3DMultipass`, then `3DEcho` | multipass, culling, echo | 3000-3500 |
| 5 The orrery | glass planets orbit on brass arms; heat shimmer over a boiler; tap a planet to visit it; blow for the whistle | R1 | translucent sort, line effects on the 3D layer, `pickMesh`, microphone | 1800 |

Targets are guesses, checked with the monitor (F4) and on the DS.

- **Models are generated by Blender scripts** (Blender 4.4, headless: `blender --background --python X.py`
  exports `.glb`). Scripts and the exported `.glb` files are both committed (e.g. `examples/showcase/models_src/`),
  so building the game never needs Blender. Flat colours, no textures (toon and edges give the look; texture
  memory stays free for viewports). The automaton is rigid parts, each bound whole to one bone; its cycles are
  keyframes from sine curves. The rear-plane sky (256 x 192) is generated too. Check with the first model: the
  bone limit of 3D-14 (the matrix stack has 31 slots) and the export's scale against the +-8 unit range.
- **Before scene work:**
  1. A recipe change across a transition. Done 2026-12-09 on the PC, DS not yet seen. Every transition covers the screen
     before the swap, so both pictures never show. Found: `changeScenes` from a `3DDual` pair to a one-screen
     recipe panicked (the main scene's new recipe was checked against the leaving bottom scene's plan); fixed in
     `SceneStage::applyChanges` (the sub engine's leaving scene unloads first), test
     `both_screens_changing_leave_before_the_new_recipe_applies`. `examples/recipe_tour` fades through 3DDual,
     3DViewport, 3DMultipass, 3DEcho and 3D every 4 s, in a loop: a minute in the PC host without a panic;
     works in melonDS (owner, 2026-12-10); DSi not yet.
     Also found, not fixed: dlscene checks a bottom Single scene's plan against the project's recipe, though the
     top scene decides it at run time (the tour's `dual_bottom` names `3DDual` only to pass).
  2. The multipass seam line (known issues above): act 4 shows it.
  3. Line effects on the 3D layer. Built 2026-12-10 (owner approved), PC tests; works in melonDS (owner); DSi not yet seen.
     The line table starts at BG0HOFS (13 / 18 words a line); a `LayerEffect` under the current `Camera3D`
     moves the 3D picture sideways (refX only, no opacity; only on frames drawn live, not with dual or
     multipass captures). The PC model draws the shifted picture without wrapping (past 256: transparent),
     as melonDS does from memory: to confirm. Tests `a_layer_effect_under_the_current_camera_moves_the_3d_picture`,
     `display_emulator_moves_each_line_of_the_3d_picture_by_bg0hofs`. Seen in `examples/recipe_tour`, step 5.
  4. 3D-18 part 2: act 2 needs the outline colours (built 2026-12-09, not yet seen on the DS) and `RearPlane3D`
     (not started).
- **Act 1, built 2026-12-10 (the film is dropped, see above).** After the owner found it flat:
  baked vertex lighting (lanterns, windows, dial, moon, ambient occlusion) with unlit materials, lit and
  outlined gears; better, but still dated (owner). The film is its own project, `examples/observatory` (each act a
  top / bottom pair of Single scenes; the 2D showcase is untouched). Models from `models/tower_blender.py` and
  `gears_blender.py` (Blender 4.4 at `C:\Program Files\Blender Foundation\Blender 4.4`). `tower_world` (tower,
  12 gear pairs, clock hands, fog, two lights) is instanced by `tower_top` and `tower_bottom`; each has a
  `TowerRise` rig (34 s rise and half turn, then a tilt to the dome) with a camera tilted +-25 degrees at 50
  degrees fov, so the pictures meet at the screens' edge. Seen on the PC (three captures): gears mesh, the
  seam lines up. Monitor: at most about 600 of 2048 polygons a screen; scene memory 50 of 64 KB (214 nodes, the
  world twice). glTF export turns quads into triangles (gear16: 260 polygons). One `Clockwork` tween drives
  every `GearTurn` (one tween per gear passed the 32-tween pool with both screens' copies).
  Next: melonDS and DSi check; streamed music; the bottom screen's caption (trick and cost); the sky
  through the oculus is plain dark blue.
- **Later, a probe, not for this demo:** motion blur in a `3DDual` scene by blending each capture with the bank's
  picture from two frames earlier, instead of a separate echo bank.

### 3D-21 Particles (planned 2026-12-10; can run beside 3D-20)
- Depends: 3D-7 (nodes), 3D-8 (sprite quads), 3D-9 (materials), 3D-10 (translucent order), 3D-3 (textures).
- Build: a `Particles3D` node drawing pooled, camera-facing textured squares; effect files that describe
  them; a runtime API that combines layers, so a game makes a spell's look from an element and a form.
  No particles exist yet, 2D or 3D (checked 2026-12-10).
- Done when: examples/features_3d gains a `sparks` scene (fire spray, frost ring, a combined steam burst) seen by
  the owner in melonDS, with its frame time and polygon counts measured on the DS (see Costs).
- Branch: `3d21-particles`, so it doesn't meet 3D-20's examples/hilltop work. 3D-20 touches no engine code
  meanwhile.

**What a particle is.** A square of one texture frame, facing the camera, with a position, velocity,
age and lifetime in fx12; its size, colour and alpha come from the layer's curves at its age. One polygon,
4 vertices each.

**Decisions proposed (owner to confirm at the start of the session):**
1. **Drawing: the CPU turns each particle's centre into camera space** (the 3D-2 rule: R^-1 (p - c), 9
   multiplies) and sends the four corners there, with the identity model matrix; no matrix per particle.
   Corners: centre +- half size along the view's x and y. Stretched along the velocity (sparks, rain) as an
   option: the two corners along the view-space velocity.
2. **Blending.** The DS has alpha blending only (no adding of light): glows are bright colours at partial
   alpha over a darker scene. Two modes per layer: **Cutout** (alpha test, no sorting, any number, cheapest)
   and **Translucent** (32 levels). A translucent pixel isn't drawn over one of the same polygon ID
   (docs/learning/3d.html 5i), so particles in one layer take IDs in turn from a range the layer is given (the
   sprite quads' way, 3D-8), and overlapping particles blend. No sorting inside a layer (order: newest last);
   layers and emitters go into the renderer's existing farthest-first translucent order as one item each.
3. **Per-particle colour by vertex colour** (the texture times the colour, lights off, as Unshaded), free.
   **Per-particle alpha** needs its own POLYGON_ATTR before a new BEGIN: quantised to 8 levels and drawn
   grouped by level, so a layer costs at most 8 BEGINs, not one per particle. Measure both ways' words.
4. **Textures: one small atlas per game** (e.g. 64 x 64, A3I5 or A5I3: the formats with alpha per texel),
   frames picked per particle (animated flames, smoke puffs) through the art converter's frames.
5. **Memory: no heap.** A fixed pool of particles per stage (`DL_PARTICLES`, e.g. 384), handed to layers in
   blocks; when full, a layer reuses its oldest. Emitters, layers and effects in fixed arrays.
6. **Effect files, `effects/NAME.effect.json`**, converted like materials (asset_pipeline/models/
   material_converter.h is the pattern) into a generated effects.cpp; each holds layers. A layer: emission
   (rate per second, or a burst count), shape (point, sphere, cone with angle, ring, line between two
   points for beams), lifetime and its random spread, speed and spread, gravity, drag, size over age, colour
   ramp over age (up to 4 keys), alpha over age, texture frames and frame rate, blend mode, alignment
   (camera-facing, stretched along velocity, flat on the ground), polygon ID range. Every key documented
   (the `///` rule) and checked with messages that say what to do.
7. **Composing, at run time:** a `Particles3D` holds up to 4 layers taken from any effects
   (`setLayer(i, "fire/embers")`) with per-layer overrides from code: tint, speed scale, emission scale,
   shape. A spell is then data: the element gives layers and tints, the form gives the shape and speeds;
   a combination merges two elements' layers (steam = water's droplets, tinted white, plus fire's
   smoke). `emitting`, `oneShot`, a `finished` signal (for freeing or pooling the node), local or world
   space (world: particles stay where they were emitted when the node moves).
8. **Where the code goes** (check with tools/check_layers.py; propose different places if the layers say so):
   the simulation as plain C++ testable on the PC (pool, step, curves; fx12; `core/random.h`) in render/3d;
   writing the quads into the GeometryList beside `render/3d/sprite_quads.h`; the node in nodes/3d,
   drawn by nodes/servers/renderer_3d; the effect converter in asset_pipeline. The simulation is shared with
   a later `Particles2D` (main engine's sprites through 3D, sub engine's OAM), not built in this piece.
- **Costs to measure on the DS (the DS-optimised rule):** simulation per particle (target: under 2 us; ARM
  code in ITCM if the measurement says so, `DL_HOT`), drawing words per particle (sprite quads: about 13;
  the geometry list holds `DL_GEOMETRY_WORDS` 8192 for all quads and particles), and frame time with 300
  particles over the look test's ruin. The monitor (F4) gets a particles row (live / pool).
- **Tests:** curves and spawn shapes (exact fx12 values), pool reuse when full, polygon IDs cycling, alpha
  grouping, camera-space corners, the converter's checks; one PC render compared with melonDS in the
  existing tolerance test, if the particles' pixels allow it.
- **Walkthrough:** a 3d.html section (5n) when the owner wants one; archive/architecture.md gets the decisions.

## Order

3D-0, 1, 2, 3, 4, 5, 6, **8** (2D through 3D pays off early), 7, 9, **9b** (call lists), 10, 11, 12, 13, 14, 15, 16,
17, 18, 19, 20, 21 (beside 20). Pieces with the same dependencies may swap if the owner prefers.
