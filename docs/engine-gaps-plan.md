# Engine gaps found while building the wizard game (plan, 2026-12-10)

Building the 3D-20 look test and its first playable slice (`examples/looktest`, scene `play`) showed
where the engine made a game work around it. This file lists each gap as a piece of work.

**One piece per session.** To catch up, a session reads this file's *Status*, its own piece, and the files
the piece names; docs/baked-3d-art.md explains the art pipeline the gaps were met in. At the end the session
updates *Status* (one line: date, commit), records decisions on its subsystem's internals page (site/internals/) (and docs/3d-plan.md's
"Decisions" if they touch 3D), and waits for the owner's approval to commit. Every piece follows the
engine's rules in AGENTS.md: a test for new engine logic, `///` docs on everything registered, the layer
check, DS costs measured in melonDS before the piece is called done.

The pieces are independent unless *Depends* says so. Suggested order: G1, G2, G3 first (they make every
later step cheaper and safer), then the rest as the game needs them.

## Status

| Piece | State |
|---|---|
| G1 quads from glTF | done 2026-12-10, commit "G1: quads from glTF" |
| G2 build-time budgets | done 2026-12-17, branch g2-budgets (f06e689 + merge of main: Sprite3D, group memberships, limits named by setting); look test: look 1095 polygons, play 1465, slot 0 full; wizard: mystic 1583, play 1369 |
| G3 input replay in the PC host | done 2026-12-11, commit "G3: input replay in the PC host" |
| G3b input replay on the DS (frame times of a replayed play) | done 2026-12-11 (archive/architecture.md, "Debug tools") |
| G4 animation layers, queue and events | done 2026-12-11, commit "G4: animation layers, a queue and markers"; the DS freeze while casting into the thicket was found and fixed 2026-12-12 (libnds' `oamUpdate` took DMA 3 from the 3D list: `platform.cpp`, `copySpriteTable`) |
| G5 groups | done 2026-12-11, commit "G5: groups" |
| G6 follow camera that stays out of walls | done 2026-12-11, commit "G6: SpringArm3D, a follow camera that stays out of walls" |
| G7 sky node | done 2026-12-12, commit "G7: Sky3D, a sky drawn behind everything" |
| G8 per-texture formats in model import settings | done 2026-12-12, commit "G8: per-texture formats in model import settings" |
| G9 tidy the look test's workarounds | not started; after G4-G8 |
| G10 sprites in the 3D world (Sprite3D) | done 2026-12-12, commit "G10: Sprite3D and AnimatedSprite3D, sprites in the 3D world"; open: frame cost of 64 sprites in melonDS (`examples/cube`, replay `sprite_crowd.txt`) |
| G11 no VRAM writes under the shown frame | done 2026-12-12: steps 1-4 built and tested (docs/learning/phase-log.md, "G11"); budget measured (32 KB = about 21 lines); flash gone in melonDS (owner, `examples/vram_swap`) |
| G12a navigation: grid search and 2D | done 2026-12-13, commit "G12a: navigation, a grid search and 2D agents" (archive/architecture.md, "Navigation"): 4.0-4.8 us a unit in melonDS, `expansionsPerFrame` 200 (under 1 ms) |
| G12b navigation: 3D bake, agents and editor | done 2026-12-13, commit "G12b: navigation in 3D, a baked grid, walking and flying agents" (archive/architecture.md, "Navigation"): 4.4 us a unit in melonDS, default 200 kept; bake 4 ms on the PC |

## G1 Quads from glTF

- **Found:** the DS draws a four-sided face as one polygon (2048 a frame). glTF stores triangles only, and
  the model converter keeps them, so every quad made in Blender costs two. The look test's frame is about
  1860 polygons before particles: ruin 1324, wizard 248, tufts 144, sky dome 128. Most of those faces were
  quads in Blender.
- **Build:** in the model converter (`duality/asset_pipeline/models/model_converter.cpp`), pair triangles
  back into quads where they share an edge, lie in one plane (within a tolerance), form a convex
  quadrilateral, and agree on material, texture coordinates and vertex colours along the shared edge. Emit
  quads with the hardware's quad primitive (`gx_command.h`; check how a mesh's packed commands begin and
  switch primitive types, and the cost of switching). Skinned meshes too: both triangles must follow the
  same bone.
- **Decisions to confirm:** the flatness tolerance (a slightly bent quad renders as the DS splits it);
  whether pairing is greedy or matched for the most quads; an import setting to turn it off.
- **Done when:** the build line reports polygons as the DS counts them (quads one each) and the look
  test's models drop by an amount measured and recorded here; melonDS shows the same picture as before.
  The PC renderer draws quads as the DS does (check `pc/ds_display/`). Tests: a cube becomes 6 quads; a
  bent pair, a concave pair and a pair across a texture seam stay triangles.
- **Decided:** 2 degrees (first 1; raised after the measurement below); greedy (file order, then flattest); UVs must keep one mapping, normals and vertex
  colours may differ; `"quads": false` turns it off. Record: archive/architecture.md, "Built (G1)". The PC renderer
  already drew quads and quad strips as the DS does (`geometry_engine.cpp`), so nothing changed there.
- **Measured** (look test, polygons / vertices a draw, before -> after): ruin 1324 / 2848 -> 895 / 2858 (1067
  at 1 degree), wizard 248 / 462 -> 169 / 460, tufts 144 / 288 -> 72 / 288, sky 128 / 288 unchanged, brambles 6 / 12
  -> 3 / 12. The frame without particles: about 1844 -> 1264 polygons. Why not more: at 1 degree, of the ruin's 580
  joinable pairs 318 bent too far (183 by 1-2, 118 by 2-5), because `ruin_blender.py` pushes every corner about
  with noise; the sky's
  48 pairs have a panorama's UVs on a dome's tapered faces (as one polygon the texture would bend); the wizard's
  refused pairs bend past 10 degrees (real creases) or span two bones.

## G2 Build-time budgets

Three limits are found only when the game runs, as a panic. Each was met in the look test.

- **Texture memory per recipe.** "3D texture memory full" came twice: a 1024 x 512 sky past 256 KB, then a
  64 x 64 tuft when Compressed4x4 had filled texture slot 0 (its texels must sit in slot 0 or 2, its block
  indices in slot 1, so recipe `3DBigTextures` holds 128 KB of Compressed4x4 texels). Build: dlscene adds
  up each scene's textures (models instanced, materials, effects, sprites drawn through 3D) per slot, with
  the placement rules of `duality/platform/three_d/texture_memory.h`, against the scene's VRAM recipe, and fails
  with the totals and what goes where.
- **Collision density.** "collision mesh 'ruin/Ruin': more than 48 triangles near one body" stopped the
  slice on the owner's first step. The converter files triangles in columns on the ground plane
  (`collision_mesh_builder.h`), and a body gets every triangle in the columns it touches, at any height.
  Build: the collision mesh builder computes the most triangles any body-sized footprint could meet (the
  capsule's radius plus a frame's move, over the cells) and fails past the engine's capacity, naming the
  place. `most_triangles_near_a_body` in `examples/looktest/models/ruin_blender.py` is a working
  reference; it errs high.
- **Polygons and vertices per scene.** The build prints each model's count but no scene total. Build: a
  scene line in the build summary with the sum of what can be drawn at once (instances, particles' maximum
  live counts), a warning past about 90 % of 2048 polygons or 6144 vertices. Culling makes this an upper
  bound; say so in the message.
- **Decisions to confirm:** errors or warnings for each; where the totals are printed; whether the
  editor's asset report shows them.
- **Also:** count each scene's group memberships (its nodes' `"groups"`, instances included) and warn
  as a scene nears `GroupMemberships::CAPACITY` (128 by default; nodes spawned from pools add theirs at
  run time). Added by G5.
- **Done when:** each budget has a test that fails a scene over it at build time, and the look test's
  scenes print their totals.

## G3 Input replay in the PC host

- **Found:** a session can build and capture a still picture, but can't press buttons (the owner's rule:
  no injected input on the desktop). Walking, the collision panic and casting each needed a round trip
  through the owner.
- **Build:** a PC host option, `--input FILE`, reading a script of held buttons by frame ("0-59 Right",
  "60 A", "90-150 A") and feeding it through the same path as the keyboard (`duality/core/input/`,
  `duality/platform/pc/`). With it, `--frames N` to quit after N frames and `--capture F1,F2 PATH` to save
  pictures at given frames, so a session can run a scene, act in it and look, without a window in focus.
  Optionally `--record FILE` writes the owner's play as such a script, to replay a bug.
- **Decisions to confirm:** the script format; whether the window shows during a replay; whether a panic
  in a replay exits with an error code (useful for tests).
- **Done when:** a test replays a short script in a headless PC host and checks the end state; the look
  test's `play` scene is walked up its steps by a script.

## G4 Animation layers, queue and events

- **Exists:** blending between animations (`AnimationPlayer::play(name, blendTime)`), one-shot animations
  (`playOnce` in model import settings), the `animationFinished` signal, `BoneAttachment3D` (a node that
  follows a bone).
- **Found:**
  - No layers or bone masks: casting while walking replaces the walk (the legs stop). A game wants the
    upper body casting while the legs keep walking.
  - No queue: the wind-up then the held cast is coded in `examples/looktest/source/wizard_player.h` by
    comparing animation names and asking whether the wind-up still plays.
  - No events: "the fire starts at the thrust" can't be marked in the animation; the script infers it
    from the wind-up ending.
- **Build (to discuss first):** a second animation layer on `AnimationPlayer` with a bone mask (bones by
  name, or a bone and its children: "Spine"), blended over the base; `queue(name)` to play one after the
  current one-shot; markers from Blender's timeline (pose markers or a naming convention on keyframes)
  converted into a signal with the marker's name.
- **Cost:** a second layer poses the masked bones twice a frame; measure on the DS with the wizard's 11
  bones.
- **Done when:** the wizard walks while casting, its wind-up queues into the cast, and the fire starts on a
  marker; tests for mask blending and marker timing.

## G5 Groups

- **Found:** finding "every bramble" needed a static list inside the `Bramble` class
  (`examples/looktest/source/bramble.h`). Every interactive kind (enemies, switches, pickups) would repeat
  it.
- **Build:** Godot-style groups on `Node`: `addToGroup(name)`, `isInGroup`, a scene file key
  (`"groups": ["burnable"]`), and `SceneTree::nodesInGroup(name, out, capacity)` or a callback form. No
  heap during play: fixed-size group tables, with a clear panic when full.
- **Decisions to confirm:** names as interned strings or hashes; table sizes; whether the editor shows and
  edits groups.
- **Done when:** the bramble finds work through a group; tests for adding, removing on exit and freeing.

## G6 Follow camera that stays out of walls

- **Found:** `examples/looktest/source/camera_rig.h` eases after the wizard and turns with L / R. Nothing
  keeps the camera out of walls or inside the level: it starts beyond the ground's edge, and in a walled
  level it would pass through walls.
- **Build:** a node like Godot's SpringArm3D: its child (the camera) sits at the end of an arm, and a
  sphere cast against collision (3D-19's casts or a cheaper DS method, per the DS-optimised rule) pulls it
  in when something is in the way. Easing and turning can stay game code or become properties.
- **Done when:** the camera stays clear of the ruin's walls in the `play` scene, measured cost per frame
  on the DS.

## G7 Sky node

- **Found:** a sky dome must follow the camera's position but never its turn; the look test does it with
  a game script (`examples/looktest/source/sky_follow.h`). The dome mesh, its panorama and its pitfalls are
  in docs/baked-3d-art.md, "The sky".
- **Build:** a small engine node (`Sky3D` or a `ScreenEnvironment` property) that draws a mesh at the
  current camera's position, first, without writing depth, so its radius doesn't matter against the far
  plane. Whether drawing it without depth is possible and cheaper on the DS is the question to answer
  first.
- **Done when:** the look test uses it instead of `SkyFollow`.

## G8 Per-texture formats in model import settings

- **Found:** `"format3d"` in a model's import settings applies to every texture of the model, so the
  grass tufts became a model of their own (`tufts.glb`) to get Palette16 beside the ruin's Compressed4x4.
- **Build:** `"textures": { "tuft": { "format3d": "Palette16", "maxTextureSize": 64 } }` beside the
  model-wide keys, the image's name as Blender exports it.
- **Done when:** a test converts a model with two textures in two formats.

## G9 Tidy the look test's workarounds

- **Depends:** G4 to G8, whichever are done.
- **Do:** replace the workarounds in `examples/looktest` (the bramble's static list went with G5): the hand-coded
  cast sequence (G4), `SkyFollow` (G7), the camera rig (G6), the separate tufts model (G8). Attach the
  spell's fire to the staff's bone with a `BoneAttachment3D` instead of an offset guessed from the pose.
  Rebuild the models once G1 lands and record the new polygon counts in docs/baked-3d-art.md.

## G10 Sprites in the 3D world (Sprite3D)

- **Found:** the look of Pokémon Black/White, where 2D pixel-art characters walk around a 3D map,
  has no node. Sprites drawn through 3D (`render/3d/sprite_quads.h`) are in screen space: an orthographic
  overlay in front of every mesh, so a character can't pass behind a wall or shrink with distance.
  Particles (`render/3d/particles/particle_emitter.h`) are world-space quads but carry no sprite frames.
- **Build:** a `Sprite3D` node in `nodes/3d/`. It draws one textured quad at its 3D position, through
  the current camera and the depth test, from a sprite texture with frames (the same art as `Sprite2D`,
  uploaded as a 3D texture). Properties: frame, flip, tint, alpha, pixel size, how it turns to the
  camera. It reuses the quad writing in `sprite_quads` and the camera maths the particles use.
- **Decided (2026-12-12, archive/architecture.md "Sprite3D"):** three billboard modes, Upright the default, the
  node's turn as the character's facing (mirrored to the camera); the pivot at the bottom middle plus an
  `offset`; `pixelSize` with `Camera3D::pixelSizeAt`; AnimatedSprite3D built in the same piece. The
  questions as they were put:
  - How it turns: all the way to the camera, only about the vertical axis (Black/White's way: stays
    upright when the camera tilts), or not at all.
  - Pixel-exact size: a world size per texel chosen so one texel covers one screen pixel at a reference
    camera distance. Otherwise the pixel art blurs or shimmers.
  - Feet on the ground: the quad's pivot is at its bottom edge, so a sprite stands on the floor and its
    depth is taken where it touches the ground.
  - Whether an `AnimatedSprite3D` follows, or frames are stepped by tweens and `AnimationPlayer`.
- **Cost:** 1 polygon and 4 vertices a sprite, plus its frames in texture memory, shared with the map.
  Measure 64 sprites on the DS.
- **Done when:** in a small example, sprites walk behind and in front of a building, stay pixel-exact at
  the reference distance, and turn the chosen way as the camera tilts. Tests cover the quad corners for
  each turning mode. Frame cost is measured in melonDS.

## G11 No VRAM writes under the shown frame

Found in the launcher (2026-12-12): a garbled flash on the DSi when a scene changed and when a grid of
icons was refilled. The launcher works around it (fades, one burst of icon changes, no `setTexture`
while open); this piece removes the cause for every game.

- **The gap.** Game code runs while the hardware still draws the last frame; `present()` commits the
  new one in VBlank. Palettes (`setNormalPalette`, extended palettes' dirty flags) and label tiles and
  maps (`DisplayState::labelTiles`) already wait for VBlank. These don't: sprite tiles
  (`Texture::uploadSprite`, `platform::writeSpriteBlocks` from `ImageTexture::set` and
  `bitmap_sprites`), image tiles (`platform::uploadImageTiles` / `writeImageTiles`, from
  `Texture::acquire` for Background2D and the keyboard), and freeing (`freeTiles`, the image pool's free),
  which lets the same frame's next allocation reuse blocks the shown OAM or map still points at.
  Anything slow in between (card reads, a scene's `ready()`) stretches the broken frame.
- **Do:**
  1. A freed sprite block or image tile becomes free only after the next `present()` (a pending
     list per engine), so a new allocation never lands under what is on screen.
  2. In-place rewrites (`writeSpriteBlocks`, `writeImageTiles` on a live handle) go to a per-frame
     queue (destination, source, bytes; a later write to the same destination replaces the earlier)
     that `present()` copies in VBlank, after the label tiles. The source must live until then:
     `ImageTexture` keeps its storage; `bitmap_sprites` checks its copies do.
  3. Writes into newly allocated space stay immediate (nothing shown points there).
  4. PC host: a checker in `platform/pc/ds_display` that logs (once per texture) a write to blocks the
     shown frame uses, so replays catch a regression; a test for the pending-free allocator and the
     queue's replace rule.
- **Decided with the owner (2026-12-12):**
  - A scene change with no transition frees one scene and loads the next in the same frame. With (1)
    both must fit at once. When an allocation fails while frees are pending, the changed screen is
    blanked for that frame (master brightness) and they are released: no panic, no garbage.
  - The VBlank budget: about 4.5 ms (71 lines). A queue over budget (measure DMA bytes per line in
    melonDS) finishes in the next VBlank (the change shows a frame late), logged; it never blocks.
- **Check:** melonDS: launcher commit 6c28a58 shows the flash (folder changes, opening the grid); a small
  example scene that swaps textures every second and blocks for 200 ms in `process()` shows it before
  and not after. Frame cost of `present()` with a full queue, measured.
- **Editor:** none to build (the editor previews through the PC host, which gets the checker in 4).

## G12 Navigation (enemies that find their way)

- **Found:** missed in the 3D plan (2026-12-13). Nothing moves a body from A to B around walls: an enemy
  can only walk straight at its target with `CharacterBody3D` and stop at the first wall. Comparable DS
  engines offer a navigation component with "move toward a point / an object", a speed, a stopping
  distance and an agent radius.
- 2D has the same gap: a `CharacterBody2D` enemy in a top-down map can only walk straight at its target.

### Decisions (owner, 2026-12-13)

- **A grid, behind an interface that admits other data later.** The search (A*, pronounced "A-star":
  the shortest path through a graph, expanding the most promising node first by "cost so far +
  estimated cost left") asks its data only for a node's neighbours, the step costs and an estimate of the
  distance to the goal. A grid is the first data source. A waypoint graph (hand-placed points), a layered
  grid (floors above each other) or a navigation mesh (the floor as convex polygons) can be added later
  as further sources, each when a game needs it, without changing the search, the queue or the agents.
- **2D reads the tile map.** A `TileMapLayer`'s tiles with collision are the blocked cells. There is
  nothing to bake.
- **3D bakes a grid on the PC at build time** from the level's collision. Each cell holds a floor height
  and flags, so ramps and stairs work. A step taller than the agent's limit is a blocked edge. Floors
  above each other are out of scope until a layered grid is added.
- **Flying enemies use the same grid with their own flag.** A cell is flyable when nothing solid stands at
  the region's flight height. Fliers ignore floor heights and keep that altitude. A full 3D grid (voxels)
  costs too much RAM and search time on the DS.
- **Replan when the target moves or the agent is stuck.** An agent searches again when its target is more
  than `replanDistance` cells (default 2) from the goal of its last search, or when it makes no progress
  for `stuckTime`. There is no timer, so agents chasing a target that stands still cost no searches.
- **Searches wait in a queue with a per-frame budget** of node expansions. When ten enemies react at
  once, their searches spread over several frames. A long search finishes a few frames later and never
  overruns a frame.
- **Split into G12a (the search and 2D) and G12b (3D).** G12a gets the search tested and measured in the
  simpler setting first.

### G12a: grid search and 2D

- **The search** goes in a new `core/navigation/` folder (an entry in `tools/check_layers.py`'s `ORDERS`).
  It is plain C++ that compiles on the PC and has a test.
  - `PathSearch<Graph>` is a template over the data source, so the inner loop makes no virtual calls. A
    data source provides `neighbours(node, visit)`, `estimate(node, goal)` and `nodeCount()`.
  - `NavigationGrid` is the first data source: width × height cells, 8 neighbours each, integer step costs
    10 straight and 14 diagonal, and an octile distance estimate (the exact cost on an open grid). A
    diagonal step needs both side cells open, so paths never cut a wall's corner.
  - Per-cell scratch (cost so far, the direction it came from, and a search stamp, so a new search needs
    no clearing) lives in one buffer. Only one search runs at a time, so one buffer serves the whole
    game. Its size comes from the largest region in the scene. The open list is a binary heap in a fixed
    pool that panics with a clear message when full. Nothing is allocated during gameplay.
  - `step(budget)` expands at most `budget` nodes and returns Running, Found or NoPath. The same search
    run in one call or in many must give the same path (a test checks it).
  - A goal or start cell that is blocked moves to the nearest open cell within 2 cells. If none is open,
    the search returns NoPath at once.
- **String pulling** turns the cell path into a few corner points. From each kept point it skips ahead
  while a straight line to the next point crosses only open cells, walking the line cell by cell (a
  supercover line, which visits every cell the line touches) with the same corner rule. The result
  holds at most `MAX_PATH_POINTS` points (32). It runs inside the queue's budget.
- **`NavigationQueue`** belongs to the region. It serves requests in order and spends the region's
  `expansionsPerFrame` (a project setting, default set from the measurement below) each frame.
- **`NavigationRegion2D`** has the properties `tileMap` (a path to a `TileMapLayer`) and `collisionMask`
  (tiles with a shape on these layers block). At `engineEnterTree` it builds a one-bit blocked grid (a
  64×64-tile map takes 512 bytes) and updates a cell when the tile map changes one. If `TileMapLayer`
  has no change notification yet, G12a adds one. A tile with any shape blocks, including slopes and
  partial shapes. 2D navigation is for top-down maps; side-view maps with gravity and jumps are out of
  scope.
- **`NavigationAgent2D`** is a child of a `CharacterBody2D` with these members:
  - properties: `region` (a path; empty means the scene's only region, and the agent panics if there are
    several), `target` (a position), `targetNode` (a path, which overrides `target`), `speed` (pixels per
    second), `stoppingDistance`, `replanDistance` (cells), `stuckTime` (seconds) and `drivesBody`;
  - signals: `reached` and `noPath`;
  - methods: `setTarget`, `stop`, `isMoving`, `nextPoint` and `desiredVelocity`.
  - With `drivesBody` on (the default), the agent sets the body's velocity toward the next point each
    frame and calls `moveAndSlide`. With it off, a script reads `desiredVelocity` and moves the body itself.
  - The agent reaches a path point when within half a cell of it, and its target when within
    `stoppingDistance`.
  - When stuck, the agent replans once. Stuck again at the same point, it emits `noPath` and stops.
- **Scene files and editor:** both node types in the scene file and the inspector, with `///` docs.
  - With a region selected, the 2D viewport tints blocked cells.
  - A path preview tool takes two clicks in the viewport and draws the found path, its points before and
    after string pulling, and the number of expansions.
- **Tests:** the search on small hand-made grids (straight line, around a wall, no path, the corner
  rule, the same path in one step or many, start or goal in a wall); string pulling; a region built
  from a tile map, and a tile edit seen by the next search; an agent in a PC test scene reaching its
  target around a wall.
- **Done when:**
  - a top-down scene (a new `chase` scene in `examples/showcase`) has three enemies reaching the player
    around walls, and replanning when the player moves;
  - in melonDS, a replay measures the cost of one expansion, the worst search on that map, and the
    frame cost with all three agents replanning at once;
  - `expansionsPerFrame`'s default is set from those numbers so that navigation stays under a stated
    share of the frame (proposal: 1 ms of the 16.7 ms frame; the owner confirms the share).

### G12b: 3D bake, agents and editor

*Depends:* G12a.

- **`NavigationRegion3D`** has the properties `cellSize` (metres), `cells` (columns × rows, at most
  128×128), `agentRadius`, `agentHeight`, `maxStep`, `maxSlope` (degrees), `flyHeight` and `overrides`.
  The region's position is the grid's corner. Each cell takes 2 bytes, a height (`u8`, in steps of the
  region's height range / 255) and flags (`u8`: walkable, flyable, room for 6 more), so a 64×64 region
  takes 8 KB of ROM. It is loaded into RAM when the scene loads.
- **The bake** runs in the scene converter (`asset_pipeline/scenes/`) on the PC, so it costs the DS
  nothing. Its result is written into the generated data the way collision meshes are
  (`asset_pipeline/models/collision_mesh_builder.h`). Its input is every `StaticBody3D` in the scene,
  each shape placed by its transform (collision meshes from `...-col` nodes, and the other shapes).
  - **Floor:** a ray cast straight down through the cell's centre finds the highest surface facing up
    within `maxSlope`.
  - **Walkable:** there is a floor, `agentHeight` of clear space above it, and no wall within
    `agentRadius` (walls are grown by the radius, so one radius serves the whole region; a larger enemy
    needs a second region).
  - **Edges:** a step between neighbouring cells is allowed when their heights differ by at most
    `maxStep`. The grid data source checks this in `neighbours`.
  - **Flyable:** nothing solid within `agentRadius` of the cell's centre at `flyHeight`.
  - **Overrides:** rectangles of cells with forced flags, painted in the editor and applied last. They
    fix the bake where it is wrong (a gap a door will close, a ledge enemies should avoid).
  - **Ideas:** Recast (the open-source navigation mesh baker) builds walkable cells the same way, with a
    height field, a clearance test and walls grown by the radius. The bake takes only these ideas and
    names Recast in CREDITS.md's "Referenced" section.
- **At run time:** `setBlocked(cellRect, bool)` closes and opens cells for doors and bridges. The next
  search sees the change.
- **`NavigationAgent3D`** has the same members as the 2D agent, plus `mode` (Walk or Fly).
  - A walker drives the body's horizontal velocity and leaves its vertical velocity to gravity and
    `moveAndSlide`.
  - A flier steers toward the next point at `flyHeight` and uses only flyable cells.
  - String pulling in 3D also checks the height step along the line, so a straight run never skips the
    stairs.
- **Editor:**
  - With a region selected, the 3D viewport draws each cell as a quad at its height, coloured by its flags
    (walkable, flyable, both, neither).
  - The editor runs the same baker in-process, when the region is selected and again when the scene is
    saved. A "Bake" button re-runs it.
  - A brush paints overrides on the grid.
  - The path preview from G12a works in the 3D viewport, for Walk and Fly.
- **Tests:** the bake on small synthetic levels (a ramp within `maxSlope` is walkable, a steeper one is
  not; a step over `maxStep` blocks the edge; a low ceiling blocks; walls grown by the radius; the
  flyable flag; an override wins); a search over stairs; `setBlocked`.
- **Done when:**
  - in `examples/looktest`'s `play` scene, a walking enemy reaches the wizard around the ruin's walls and
    up a ramp or stairs, and a flying enemy crosses over a low wall the walker goes around;
  - in melonDS, a replay measures the cost of one search on that level and of the agents replanning at
    once, and the cost stays within G12a's budget;
  - the bake's time on the PC is recorded, so a slow build has a known cause.

### Not now (each added when a game needs it)

- Waypoint graphs, layered grids for floors above each other, and navigation meshes: further data
  sources for `PathSearch`.
- Agents avoiding each other. They bump through physics only.
- Several agent radii in one region.
- Flight at varying heights.

## Not gaps (recorded so nobody builds them)

- Climbing steps: the character controller has no step-up; collision for steps is a ramp
  (docs/baked-3d-art.md, "Collision"), which is cheaper on the DS.
- The sky dome's half-texel coordinates: a clamped texture (Blender's image extension "Extend", exported
  as a clamp-to-edge sampler, which the converter reads as no repeat) avoids the wrap without them.
