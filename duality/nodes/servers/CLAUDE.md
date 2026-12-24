# nodes/servers

The passes that do a domain's work over the node types, once a frame: drawing, overlaps and queries,
and the GUI's focus and taps. A server walks the tree and reads the nodes' own fields, so this folder
sits above `nodes/2d/`, `nodes/3d/` and `nodes/gui/` and includes them. Godot's servers sit below its
nodes instead; site/internals/decisions.md, "Servers read the nodes", says why Duality's don't. The trees
that own these servers and call them are in `nodes/tree/`.

## Parts

- `renderer.h` (start here): the 2D Renderer, sprites, labels, image layers, line effects and windows
  into a `DisplayState` (its header lists the steps; site/internals/rendering-2d.md, "Sprites").
- `renderer_3d.h`: adds the 3D nodes to the geometry list (docs/learning/3d.html, sections 5f to 5h);
  `raw_three_d_registers.h` is the raw level beneath it.
- `physics_server.h`, `physics_server3d.h`: the overlap pass, the ray and shape casts, and what overlaps a
  circle, box, point or sphere. Each
  `SceneTree` owns one of each.
- `gui_input.h`: focus, taps and drags over the Controls (the rules are in `nodes/gui/control.h`).

## Invariants

- The renderers fill plain data, so `tests/nodes/servers/` checks them on the PC. The one hardware call
  is `renderer_3d`'s culling setup (`platform::runGeometryTests`, box tests on the geometry engine).
- VRAM writes reach the hardware through the platform's queue in VBlank (`platform/vram_write_queue.h`,
  docs/learning/phase-log.md, "G11"); a renderer that needs a new VRAM resident uses that path.
- 3D is built before the 2D Renderer: raw commands (`tree()->geometry()`), then `renderer_3d`, then
  sprites drawn as quads after the meshes.
- A new drawn node type is added to the renderer's walk; the node holds its state and textures, the
  renderer draws it.

## Gotchas

- `tree()->geometry()` and `rawThreeD()` return nullptr on a tree that draws no 3D this frame (the
  other engine's, or a tree built on its own for tests and the editor's preview, which has no stage).
  Check before use.
