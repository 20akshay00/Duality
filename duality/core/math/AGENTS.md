# core/math

Fixed-point maths for gameplay and 3D, shaped after Godot's core/math. Everything is constexpr where it can
be; compile-time checks live in `duality/core/tests.cpp`, run-time sweeps in `tests/core/`.

## Layers (includes point down only)

- `scalar/`: numbers. `fixed.h` (`fx12`, 20.12), `intrinsics.h` (hardware divide/sqrt; the engine's only
  `__NDS__` switch outside platform/), `trig.h` (binary radians, 32768 = one turn), `scalar.h`, `easing`.
- `linalg/`: vectors and maps. `vector2/3/4`, `basis` (3x3), `quaternion`, `euler_angles` (YXZ, ints),
  `transform` (2D), `transform3d`, `projection` (4x4), `gx_matrix` (the hardware's matrix word order).
- `geometry/`: shapes and queries built on linalg. `aabb`, `plane`, `frustum`, `convex_polygon`,
  `point_cast` (the 2D physics primitive), `rounded_core` (the 3D one: spheres and capsules cast against
  convex cores grown by a radius; moveAndCollide, rays), `segment_push_out` (the cheap 3D one:
  moveAndSlide's push out of triangles, segments, boxes, planes), `collision_mesh` (a level's triangles,
  planes stored by the converter), `circle` (the pixels a circle covers, in integers),
  `evenly_spaced_curve` (Bezier chains sampled at equal distances: Path2D and Path3D).

An operation that involves a shape lives with the shape: `Transform3D * Plane` in `plane.h`,
`Transform3D * AABB` in `aabb.h`, `Frustum::fromCamera(projection, transform)` in `frustum.h`.

## Gotchas

- Column vectors (`M * v`); the DS multiplies row vectors, so `toGx()` sends our columns as its rows.
- Angles are ints in binary radians and wrap for free; never fx12 radians.
- Products go through `fromProductSum` (64-bit intermediate) where 20.12 * 20.12 would overflow.
