# The walk scene's slowdown: findings (2026-12-06)

examples/cube `walk` crawls in melonDS and on the DSi, and eventually freezes on the DSi (3d-plan.md, Known
issues). This page records what was measured, what was changed to measure it, and what is only suggested.
Nothing here is committed.

## How it was measured

- melonDS 1.0 RC, release ROM (`build START_SCENE=walk`, -O2, Thumb), muted, OSD off, no input: **the player
  stands still** in every row below.
- `WalkingPlayer::process` timed `moveAndSlide()` with `platform::ticks()`, averaged over 60 frames, and
  wrote it into the `SceneHelp` label (melonDS doesn't save `debug::log` output here). One screenshot per
  build.
- Counters inside `castMesh` and `castSegmentCore` (scratch code) split the time further. The timer calls
  themselves add a little to every figure.

## Measured

| Build | moveAndSlide per frame | Frame | Triangles tested per frame |
|---|---|---|---|
| As committed (426e163) | 15.3 ms | 33.4 ms (30 fps) | 26 |
| + reject triangles whose box misses the query box | 7.4 ms | 16.7 ms (60 fps) | 12 |
| + `rounded_core.cpp` compiled as ARM, not Thumb | 4.9 ms | 16.7 ms | 12 |
| + reject triangles by distance from their plane | 5.0 ms (no change) | 16.7 ms | 12 |
| + normals made unit vectors once, not per candidate | 4.8 ms | 16.7 ms | 12 |
| + face shortcut (below) | not shown on screen; the casts alone 3.06 ms | not shown | 12 |

Split per triangle (12 a frame), before the face shortcut:

- building the triangle (transform, face normals): about 40 Âµs;
- the exact cast (`castSegmentCore`): about 560 Âµs in Thumb, 360 Âµs in ARM;
  - its distance test (`coreSegmentDistance`): about 110 Âµs;
  - its feature tests (`castSegmentFeatures`: faces, edges, corners, sides): about 230 Âµs, cut to about
    130 Âµs by the face shortcut.

On the PC (scratch test over the real `level.glb`, test build at -O1 with UBSan): no hang, no growth over
time; walking up the ramp at most 0.55 ms per `moveAndSlide`; 32 directions x 400 frames with jumps into the
steep slope, walls and pillars at most 1.2 ms and 4 slides. Every loop in the cast code has a fixed limit.

## What follows from the measurements

- Standing still, one character's collision cost a whole frame before the changes. The cost is the exact
  cast per triangle: tens of thousands of cycles each, 64-bit products, divisions and square roots, run
  for every triangle near the capsule and for each cast `moveAndSlide` makes.
- Thumb code made it about 1.5 times slower (no 64-bit multiply instruction in Thumb).
- Hardware divides and square roots were not the main cost: doing fewer of them saved about 2 %.

## Not known

- **The cost while walking** after these changes. Not measured: no input was injected.
- **Whether the freeze is the same problem.** The DSi log (911a14f) puts the time in `process()`, but a
  frame running long has not been shown to cause a hang.
- Why a standing player tests 12 triangles when about 4 lie under the capsule. Possibly three casts a frame
  (the move, then the snap after a frame off the floor): not checked.

## Suggestions, not decisions

1. **Keep** (exact: they return what the old code returned, up to ties): the box rejection in
   `forTrianglesNear`, the plane rejection in `castMesh`, the face shortcut at the top of
   `castSegmentFeatures`, the deferred normals in `coreDistance` / `coreSegmentDistance`. Run the full tests
   and the walking checks before trusting them; only the standing case was measured.
2. **ARM for the collision code**: compile `rounded_core.cpp` and `collision_mesh.cpp` as ARM through a
   macro in `intrinsics.h` (the one `__NDS__` switch), instead of the scratch `#pragma`.
3. **The larger question, for the owner:** `moveAndSlide` is built on exact time-of-impact casts written
   for any convex shape. DS-era games mostly moved the character and then pushed it out of nearby triangles
   (nearest point on each triangle, at most one division), with one downward ray for the floor; at 0.05 m a
   frame against a 0.35 m radius nothing passes through a wall between frames. That might be 10-20 times
   cheaper per triangle. **Estimate, not measured**; it would change a 3D-19 decision, and its own
   behaviour (corners, steps, slopes) would need the same tests the casts have.

## The working tree's scratch changes (to remove or keep deliberately)

- `examples/cube/source/walking_player.h`: timing, counters, the label text.
- `duality/core/math/geometry/collision_mesh.cpp`: counters and `platform::ticks()` (a layer violation:
  scratch only); the box and plane rejections (suggestion 1).
- `duality/core/math/geometry/rounded_core.cpp`: the `#pragma GCC target("arm")`, the clock hook and
  counters in `castSegmentCore`; the face shortcut, deferred normals and hoisted axis (suggestion 1).
- `tests/nodes/3d/test_walk_level_scratch.cpp`: the PC walk.
- Scratch capture script: `C:\Users\saksh\AppData\Local\Temp\claude\s\897308819803\scratchpad\melon_capture.ps1`.

## Outcome (2026-12-06, later)

Committed: suggestions 1 and 2 (the rejections, the face shortcut, the deferred normals; `DL_ARM_FILE` for
`rounded_core.cpp` and `collision_mesh.cpp`), with tests. Standing, moveAndSlide 3.4 ms a frame in melonDS
(60 fps), from 15.3. A cast written for triangles only (`castCapsuleTriangle`, on the local branch
`scratch/lean-cast` with the measuring code) cut the casts 4-5 times again, standing and walking; not yet
committed. Its own cost per triangle (about 68 Âµs standing, no distance test run) is still unexplained.

## Next: step 2, the triangle cast (agreed 2026-12-07)

1. Find and fix the lean cast's worst miss (1.2 cm against brute force: `test_lean_cast_scratch.cpp` on
   `scratch/lean-cast`), with a test that fails without the fix.
2. Port `castCapsuleTriangle` to main without the measuring code; `castMesh` uses it for capsules against
   triangles; `castSegmentCore` stays for boxes.
3. The random comparison becomes a kept test (hit/miss and contact within a tolerance, a cap on cases that
   differ); the existing collision and walking tests run on the new path.
4. One melonDS measurement, standing and on the scripted walk, for the commit message.
5. `core/math/CLAUDE.md`: which cast serves which shape; this page and 3d-plan.md's status.

The general cast's own misses (as often as the lean one's; once 4.8 cm) are recorded here, not fixed in
step 2: after it, the general cast serves boxes only. Then step 3 (one DSi run: frame rate, the freeze),
step 4 (cycle calibration: why a triangle still costs about 4 500 cycles).

## Decision (2026-12-09): push-out replaces the casts for characters

The owner: the lag is unacceptable; the engine should use methods made for the DS. Suggestion 3 is chosen
over finishing step 2 above. The lean cast stays on `scratch/lean-cast` as the fallback.

1. **Baseline:** measure the lean cast walking in melonDS (the branch's scripted walk), standing and moving,
   so the new path has a number to beat.
2. **Push-out for CharacterBody3D (capsule) against meshes:** move, then push the capsule out of each nearby
   triangle along the nearest point (at most one division per triangle), a few passes; one downward ray for
   the floor and slopes. **Budget: under 1 ms a frame for one character walking, in melonDS.** Tests: walls,
   corners, steps, the ramp, the steep slope (the walk-level test), and no tunnelling at the scene's speeds
   (state the speed limit it relies on in the node's docs). Record the 3D-19 decision it changes in
   3d-decisions-done.md and `core/math/CLAUDE.md`.
3. One DSi run: frame rate, and whether the freeze is gone.

If the budget or the slopes fail, fall back to the lean cast (steps 1-5 above).

Step 1's baseline was already on `scratch/lean-cast` (melonDS, walking in a circle, Âµs per frame):
moveAndSlide 1132 with the lean cast, 3206 with main's general cast; the lean casts themselves 493, building
triangles 171.

Choices for step 2 (owner, 2026-12-09):
- **All shapes** by push-out inside moveAndSlide (triangles, spheres, capsules, boundaries, boxes);
  moveAndCollide and castShape keep the exact casts.
- **Triangle planes in ROM**: the converter stores each triangle's unit normal and offset; queries move the
  capsule into the mesh's own space. A mesh body scaled unevenly panics.
- **Substeps** of at most half the radius, so a fast body can't pass through a wall.

## Step 2 result (2026-12-09)

Built: `segment_push_out.h` (nearest points against triangles, segments, boxes, planes), triangle planes
in the converter's output, `PhysicsServer3D::piecesNear`, and moveAndSlide by substeps and push-out. All
889 tests pass (new: hand cases, 20 000 random triangles against `coreSegmentDistance`, a 3 m-a-frame fall
onto a 0.1 m slab, an evenly and an unevenly scaled mesh).

melonDS, release ROM, examples/cube `walk` (scratch timer, removed), Âµs of moveAndSlide:

| Case | Push-out | Lean cast | Main's cast |
|---|---|---|---|
| Standing (average) | 313 | 1451 | 3735 |
| Walking in a circle (average) | 654 | 1132 | 3206 |
| Walking, worst single frame | 1719 | not measured | not measured |

The average is within the 1 ms budget; the worst frame is not. Known limit: the push's direction is a
few percent off when the capsule's axis comes within a few cm of an edge (rounding), which its steps
avoid.

## The worst frame (2026-12-09)

Counters in the worst frame of a 30 s circle walk (melonDS; the timers add a little to every figure):
14 pieces, 28 push tests (2 passes), 823 µs in them: 19 triangles rejected by their plane, 1 face case,
8 edge cases (264 µs, about 33 µs each); taking the capsule into the mesh's metres, once per triangle,
262 µs. Finding the pieces 126 µs; the final move, computing the shape again, 68 µs.

Changed, each from those figures: the capsule is taken into a mesh's metres once per mesh and position;
a triangle whose box misses the capsule's (grown by the radius) is rejected before the edge tests;
`collision_object3d.cpp` and `character_body3d.cpp` compile as ARM; the final move shifts the stored
shape; finding pieces reuses the mesh's stored inverse transform.

After (no counters, 2 220 walking frames): standing 204 µs, walking 285 µs on average, worst frame
574 µs, no frame over 1 ms. DSi (owner, 2026-12-09): the frame rate looks fine, and walking onto the
incline no longer freezes it. Done.
