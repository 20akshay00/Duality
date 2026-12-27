# nodes/tree

What runs a scene each frame. A `SceneTree` holds one screen's nodes and runs the passes over them; a
`SceneStage` holds the two trees (one per 2D engine) and decides everything that concerns both. The
passes that walk the node types (rendering, physics, GUI input) are in `nodes/servers/`; the trees own
them and call them in the frame's order. The node types themselves live in `nodes/2d/`, `nodes/3d/`,
`nodes/gui/` and `nodes/object/`.

## Parts

- `scene_tree.h` (start here): the root, scene loading, the per-frame passes, `queueFree`. One tree's
  scene memory and frame memory. Walkthrough: docs/learning/scenes.html.
- `scene_stage.h`: the two trees, which physical screen each engine drives, scene changes, moves and
  swaps, the VRAM recipe, input muting, and the order in which 3D and 2D are drawn.
- Frame-counted helpers: `tween.h` (one pool for the whole game), `timer.h`, `keyframe_animation.h`
  (played by `nodes/3d/skeleton/animation_player.h`), `transition.h` (docs/learning/transitions.html).
- `pausing.h`: which nodes run this frame: the pause, hit-stops, slow motion (site/internals/frame.md, "Pausing").
- `scene_pool.h`: scene instances spawned in slots that are used again; a pool grows unless given a capacity.
- `idle_frames.h`: idle frames (site/internals/frame.md): which frames run when the
  game turns the mode on.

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
- A part that changes the picture over time asks for its frames (`idle_frames::requestFrame` or
  `requestFrameIn`), and a frame-counted part advances by `idle_frames::step()`, not by 1. A new
  node type with an `engineProcess` that animates must do both, or it freezes with idle frames on.
- **A pass that moves things outside `engineProcess()` asks `pausing::runs(node)`** (tweens, coroutines,
  camera smoothing and overlap signals do), or they go on while the game is paused. One that calls game
  code for a node also holds a `pausing::InputOf`.
- No heap during gameplay. Nodes live in scene memory (the two trees share one block), and so do scene
  pools' slots; tweens use fixed slots. Both panic with names when full.
- Below `SceneStage` everything speaks of `Engine` (Main, Sub). Only the stage's API maps to physical
  screens (`engineOn()`).
