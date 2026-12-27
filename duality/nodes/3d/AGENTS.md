# nodes/3d

The 3D node types, Godot-shaped (units, axes and names are Godot's). They describe the world; the 3D
renderer (`nodes/servers/renderer_3d.h`) and the PhysicsServer3D (`nodes/servers/physics_server3d.h`) walk the
tree once per frame and do the work. Below them, `render/3d/` holds meshes, materials, skeleton data and
particle drawing, and `platform/` the command list and VRAM. Walkthrough: docs/learning/3d.html (each
header names its section); design and decisions: docs/learning/phase-log.md, "Phase 19", and docs/3d-plan.md.

## Parts

- At the top: `node3d.h` (start here: transform, visibility, the fixed-point rules), `camera3d.h`,
  `mesh_instance3d.h`, `directional_light3d.h`; the looks with one node each (`sky3d.h`,
  `shadow_volume3d.h`, `rear_plane3d.h`, `particles3d.h`, `sub_viewport.h`).
- `skeleton/`: a model's skeleton, its animations (`animation_player.h`, which also plays keyframe
  animations) and what rides on a bone (`bone_attachment3d.h`).
- `physics/`: `CollisionObject3D` (start here: shapes, layer, mask), areas, bodies, `RayCast3D`,
  `SpringArm3D`. No simulation; only spheres and capsules move by themselves. The server carries characters on
  static bodies that move (`PhysicsServer3D::carryCharacters`; site/internals/physics.md, "Moving platforms").
- `navigation/`: `NavigationRegion3D` (a grid baked on the PC from static bodies) and `NavigationAgent3D`
  (steers its parent `CharacterBody3D`, so above `physics/`).
- `paths/`: `Path3D` and `PathFollow3D`, twins of `nodes/2d/paths/` over the same curve code.
- `sprites/`: `Sprite3D` and `AnimatedSprite3D`, pixel art standing in the world as one quad each.

## Invariants

- All maths is fixed point (`fx12`, 1/4096 metre). A node rebuilds its basis from position, rotation and
  scale, never accumulates turns, and only when those or its parent's transform changed (caches key on
  `transformStamp()`). Inside `process()`, `globalTransform()` is last frame's.
- The renderer finds nodes by type (`node.as<T>()`) and sends everything camera-relative. A new drawn
  type is added to `renderer_3d.cpp`'s walk; the node holds its state and textures, the renderer draws.
- Order within a frame: sky first, then solid meshes (with opaque sprites and cutout particles), shadow
  volumes, then see-through meshes, sprites and particles, farthest first. The first four visible
  lights are used; a fifth is left out without a warning.
- Budgets the hardware drops past: 2048 polygons and 6144 vertices a frame (the build warns at 90 %),
  the frame's command list (`DL_GEOMETRY_WORDS`), the stage's particles (384 by default, `DL_PARTICLES`).
- One 3D engine, on the main engine's screen. Dual-screen 3D (a VRAM recipe) and `SubViewport`s take
  alternate frames from it and can't be on together; `SceneStage::threeDEngine()` says whose turn it is.

## Gotchas

- Textures are held (`Texture::acquireQuad`) while a node is in the tree; a script's material or mesh
  change shows the next frame. Materials are shared like Godot's resources.
- A shadow volume's polygon ID comes from its parent's material, so casters need an ID of 1 or more.
- `RearPlane3D` rewrites 256 KB of VRAM when its inputs change; never change them every frame.
