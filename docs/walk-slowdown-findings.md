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

- building the triangle (transform, face normals): about 40 µs;
- the exact cast (`castSegmentCore`): about 560 µs in Thumb, 360 µs in ARM;
  - its distance test (`coreSegmentDistance`): about 110 µs;
  - its feature tests (`castSegmentFeatures`: faces, edges, corners, sides): about 230 µs, cut to about
    130 µs by the face shortcut.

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
committed. Its own cost per triangle (about 68 µs standing, no distance test run) is still unexplained.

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
