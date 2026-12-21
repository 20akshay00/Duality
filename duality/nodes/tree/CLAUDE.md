# nodes/tree

What runs a scene each frame. A `SceneTree` holds one screen's nodes and runs the passes over them; a
`SceneStage` holds the two trees (one per 2D engine) and decides everything that concerns both. The
renderers here read the tree and fill a `DisplayState` and the frame's 3D command list; `render/` and
`platform/` below turn those into hardware writes. The node types themselves live in `nodes/2d/`,
`nodes/3d/`, `nodes/gui/` and `nodes/object/`.

## Parts

- `scene_tree.h` (start here): the root, scene loading, the per-frame passes, `queueFree`. One tree's
  scene memory and frame memory. Walkthrough: docs/learning/scenes.html.
- `scene_stage.h`: the two trees, which physical screen each engine drives, scene changes, moves and
  swaps, the VRAM recipe, input muting, and the order in which 3D and 2D are drawn.
- `renderer.h`: the 2D Renderer, sprites, labels, image layers, line effects and windows into a
  `DisplayState` (its header lists the steps; docs/architecture.md, "DS renderer"). `renderer_3d.h`
  adds the 3D nodes to the geometry list (docs/learning/3d.html, sections 5f to 5h);
  `raw_three_d_registers.h` is the raw level beneath it.
- `physics_server.h`, `physics_server3d.h`: the overlap pass and the ray and shape queries.
- Frame-counted helpers: `tween.h` (one pool for the whole game), `timer.h`, `keyframe_animation.h`
  (played by `nodes/3d/animation_player.h`), `transition.h` (docs/learning/transitions.html).
- `gui_input.h`: focus, taps and drags over the Controls; `scene_pool.h`: scene instances spawned in
  fixed slots.

## Invariants

- The frame's order is `loop()` in `duality/app.cpp`: input, GUI pass, `process()`, tweens,
  transitions, propagation and cameras, physics overlaps, `applyFrees`, audio, render, `present()`,
  then scene changes, moves and swaps. The list at the top of `scene_tree.h` is a subset. A pass that
  reads global transforms goes after propagation.
- `process()` walks a list copied into frame memory first: a node added during the pass starts next
  frame, a node removed is skipped. Frame memory is reset at every such walk; nothing may hold a pointer
  into it across passes.
- Scene changes, plan changes, moves, swaps and frees happen at the end of the frame (or when a
  transition's "out" covers the screen), never in the middle of a pass. Code that requests one
  continues safely in the current frame.
- No heap during gameplay. Nodes live in scene memory (the two trees share one block); tweens and
  scene pools use fixed slots and panic with names when full.
- Below `SceneStage` everything speaks of `Engine` (Main, Sub). Only the stage's API maps to physical
  screens (`engineOn()`).
- The renderers fill plain data, so `tests/nodes/tree/` checks them on the PC. The one hardware call is
  `renderer_3d`'s culling setup (`platform::runGeometryTests`, box tests on the geometry engine).
  VRAM writes reach the hardware through the platform's queue in VBlank (`platform/vram_write_queue.h`,
  architecture.md, "G11"); a renderer that needs a new VRAM resident uses that path.
- 3D is built before the 2D Renderer: raw commands (`tree()->geometry()`), then `renderer_3d`, then
  sprites drawn as quads after the meshes.

## Gotchas

- `tree()->geometry()` and `rawThreeD()` return nullptr on a tree that draws no 3D this frame (the
  other engine's, or a tree built on its own for tests and the editor's preview, which has no stage).
  Check before use.
