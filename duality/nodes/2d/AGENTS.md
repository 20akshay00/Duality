# nodes/2d

The 2D node types a scene is made of, Godot-shaped. They describe what to show; the Renderer
(`nodes/servers/renderer.cpp`) and the PhysicsServer (`nodes/servers/physics_server.h`) walk the tree once per
frame and do the work. Below them, `render/` holds the plain data drawn (textures, tile maps, text).

## Layers, lowest first (`ORDERS` in `tools/check_layers.py`)

- `canvas/`: `Node2D` (start here: transform, visibility, modulate, z order), then what puts something on a
  screen (sprites, backgrounds, tile map layers) and what places the view (`Camera2D`,
  `CanvasLayer`, `Parallax2D`, `Marker2D`). The `Screens` enum lives in `canvas/sprite2d.h`.
  Walkthroughs: docs/learning/art.html, docs/learning/tilemaps.html, docs/learning/text.html.
- `on_screen/`: where a node shows on the screens (`screen_place.h`, used by sound players and anchors too)
  and `VisibleOnScreenNotifier2D`, which the SceneTree checks once a frame. site/internals/gameplay-helpers.md,
  "What is on the screen".
- `text/`: `Label` (a line, or lines wrapped at a `width`, on the text layer), `WorldLabel2D` (a Label drawn as a
  sprite, `render/2d/sprite_text.h`) and `RichTextLabel` (wrapped lines, baked
  markup, a reveal; docs/dialogue-plan.md, D2). Both draw through `render/text/label_text.h`. A text
  that is a key of the game's strings.csv shows its translation (`autoTranslate`) and is looked up again
  on `engineLanguageChanged`. `text()` is the key as written; code that draws or measures the text
  uses `displayedText()`.
  `MessageLog` posts lines one after another onto its Label children (site/internals/text-and-dialogue.md).
- `physics/`: `CollisionObject2D` (start here: shapes, layer, mask), areas, bodies, ray and shape casts. No simulation: code moves bodies, and the server carries
  characters on static bodies that move (`PhysicsServer::carryCharacters`; site/internals/physics.md, "Moving
  platforms"). `CharacterBody2D::moveAndSlide` pushes characters with a `weight`, and they carry what stands on them
  (same page, "Pushing"). Bodies include `canvas/tile_map_layer.h` for tile collision, and areas to
  detect tiles marked `area` (site/internals/physics.md, "Tiles that areas detect").
  docs/learning/physics.html.
- `effects/`: per-screen looks (`ScreenEnvironment`), hardware windows (`ScreenWindow`) and line
  effects (`LayerEffect` on one layer, `ScreenEffect` on a whole screen, `RawLineEffect` on the raw
  registers). docs/learning/compositor.html.

- `navigation/`: `NavigationRegion2D` (a tile map's walls as a grid, and the queue of path searches) and
  `NavigationAgent2D` (steers its parent `CharacterBody2D`). The search itself is in `core/navigation/`.
  site/internals/physics.md, "Navigation".
- `paths/`: `Path2D` (a Bezier curve, sampled at equal distances) and `PathFollow2D` (placed on it by
  `progress`, in `propagate()`). Their 3D twins are in `nodes/3d/paths/`. site/internals/gameplay-helpers.md, "Paths".
- `particles/`: `Particles2D` (a Sprite2D drawn once per particle; the Renderer's `collect` expands it)
  and `ParticleEmitter2D` (the simulation, testable alone). site/internals/gameplay-helpers.md, "2D particles".

`physics/` and `effects/` don't include each other.

## Invariants

- Textures are reference counted per screen: set a sprite's texture and screens through its functions,
  never the fields, or VRAM uploads go wrong.
- Line effects run once per frame before the screen is drawn, for all 192 lines; the HBlank DMA copies
  the results. `line()` runs 192 times a frame: keep it cheap, and do per-frame work in `process()`.
- Hardware limits are counted, not panicked on: a third shaped window, a second screen's backdrop
  effect. The resource monitor (F4 in the PC host) shows what was left out.
- Code that reads a layer's cells goes through `TileMapLayer::map()`: a layer with `changeableCells` shows its
  own copy, whose changes are listed for whoever caches something made from them (`render/2d/cell_changes.h`).
  A streamed map's copy holds only the changed cells (`render/2d/cell_overrides.h`); `MapChanges`
  (`canvas/map_changes.h`) carries them in a save.
- One class per file; every registered property has a `///` doc (the editor's tooltips).
