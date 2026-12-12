# Engine gaps found while building the wizard game (plan, 2026-12-10)

Building the 3D-20 look test and its first playable slice (`examples/looktest`, scene `play`) showed
where the engine made a game work around it. This file lists each gap as a piece of work.

**One piece per session.** To catch up, a session reads this file's *Status*, its own piece, and the files
the piece names; docs/baked-3d-art.md explains the art pipeline the gaps were met in. At the end the session
updates *Status* (one line: date, commit), records decisions in architecture.md (and docs/3d-plan.md's
"Decisions" if they touch 3D), and waits for the owner's approval to commit. Every piece follows the
engine's rules in CLAUDE.md: a test for new engine logic, `///` docs on everything registered, the layer
check, DS costs measured in melonDS before the piece is called done.

The pieces are independent unless *Depends* says so. Suggested order: G1, G2, G3 first (they make every
later step cheaper and safer), then the rest as the game needs them.

## Status

| Piece | State |
|---|---|
| G1 quads from glTF | done 2026-12-10, commit "G1: quads from glTF" |
| G2 build-time budgets | not started |
| G3 input replay in the PC host | done 2026-12-11, commit "G3: input replay in the PC host" |
| G3b input replay on the DS (frame times of a replayed play) | done 2026-12-11 (architecture.md, "Debug tools") |
| G4 animation layers, queue and events | done 2026-12-11, commit "G4: animation layers, a queue and markers"; open: an intermittent DS freeze (melonDS) while casting into the thicket, cause not found; render 9 ms a frame while the fire burns |
| G5 groups | done 2026-12-11, commit "G5: groups" |
| G6 follow camera that stays out of walls | done 2026-12-11, commit "G6: SpringArm3D, a follow camera that stays out of walls" |
| G7 sky node | done 2026-12-12, commit "G7: Sky3D, a sky drawn behind everything" |
| G8 per-texture formats in model import settings | done 2026-12-12, commit "G8: per-texture formats in model import settings" |
| G9 tidy the look test's workarounds | not started; after G4-G8 |
| G10 sprites in the 3D world (Sprite3D) | done 2026-12-12, commit "G10: Sprite3D and AnimatedSprite3D, sprites in the 3D world"; open: frame cost of 64 sprites in melonDS (`examples/cube`, replay `sprite_crowd.txt`) |
| G11 no VRAM writes under the shown frame | done 2026-12-12: steps 1-4 built and tested (architecture.md, "G11"); budget measured (32 KB = about 21 lines); flash gone in melonDS (owner, `examples/vram_swap`) |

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
  colours may differ; `"quads": false` turns it off. Record: architecture.md, "Built (G1)". The PC renderer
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
  the placement rules of `duality/platform/texture_memory.h`, against the scene's VRAM recipe, and fails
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
  Particles (`render/3d/particle_emitter.h`) are world-space quads but carry no sprite frames.
- **Build:** a `Sprite3D` node in `nodes/3d/`. It draws one textured quad at its 3D position, through
  the current camera and the depth test, from a sprite texture with frames (the same art as `Sprite2D`,
  uploaded as a 3D texture). Properties: frame, flip, tint, alpha, pixel size, how it turns to the
  camera. It reuses the quad writing in `sprite_quads` and the camera maths the particles use.
- **Decided (2026-12-12, architecture.md "Sprite3D"):** three billboard modes, Upright the default, the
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

## Not gaps (recorded so nobody builds them)

- Climbing steps: the character controller has no step-up; collision for steps is a ramp
  (docs/baked-3d-art.md, "Collision"), which is cheaper on the DS.
- The sky dome's half-texel coordinates: a clamped texture (Blender's image extension "Extend", exported
  as a clamp-to-edge sampler, which the converter reads as no repeat) avoids the wrap without them.
