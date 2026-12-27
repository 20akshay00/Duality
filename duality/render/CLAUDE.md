# render

What the DS draws, as plain data: it knows no nodes. The Renderer (`nodes/servers/`) reads the tree and
hands this layer what to draw (a Label passes a TextBox, a Sprite2D a texture and position). Below it,
`platform/` owns the hardware: registers, VRAM banks (`vram_recipe.h`), the 3D command list, and the
3D texture formats and texture-memory books (`platform/three_d/`).

## Layers, lowest first (`ORDERS` in `tools/check_layers.py`)

- `text/`: fonts, label text drawn into BG1 (rich text too: `text_lines.h` lays out its lines,
  `markup_codes.h` is its baked markup), debug text on BG0, the keyboard's picture.
  Walkthrough: docs/learning/text.html.
- `textures/`: `Texture` (start here), its 3D form, nine-patch pieces (`nine_patch.h`: which piece is which size), sprite palette slots, the bitmap palette, run-time
  textures (image, canvas), and `screen_plan_change` (docs/learning/screen-plan.html).
- `2d/`: bitmap sprites, text drawn into a sprite (`2d/sprite_text.h`), tinted palettes, tile sets and maps, screen effects, window masks. A map
  layer past 64 cells is streamed: `TileMapData` reads its cells through `2d/map_chunk_cache.h`
  (32x32-cell chunks of the ROM file maps/chunks.bin, prefetched by the Renderer as the camera
  moves; a cell read outside the loaded chunks is a stall, counted by the resource monitor). Cells the game
  changed (`2d/cell_overrides.h`) are written over each chunk as it loads.
- `3d/`: meshes, skeletons and animation, materials, fog, sprites drawn as 3D quads (screen-space overlay and
  sprites standing in the world), particles
  (simulation and drawing; `3d/particles/`, start at `particle_emitter.h`). docs/learning/3d.html.

`2d/` and `3d/` don't include each other.

## Invariants

- A screen plan or VRAM recipe change lays video memory out again: everything in it is uploaded again
  by its owner, so a new kind of VRAM resident must hook into `screen_plan_change`. That is why
  `textures/` sits above `text/`.
- Palettes are shared: every sprite of a texture uses the texture's palette slot on that screen. A tint
  (`modulate`) uses a copy (`2d/palette_tints.h`), never edits the shared palette.
- The bitmap palette shares the background palette with text: label palettes and the debug text own
  fixed entries (see `textures/bitmap_palette.h`); `DL_MARKUP_COLORS` decides how many.
