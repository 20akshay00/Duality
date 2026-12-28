# 2D rendering

The DS has two 2D engines, the main engine and the sub engine, one per screen. Each draws up to 128
hardware sprites and four background layers, BG0 to BG3, and composes them line by line as the
screen is drawn. Duality draws 2D in two steps. The `Renderer` (`nodes/servers/renderer.h`) walks
the tree once a frame and writes a `DisplayState`, plain data that describes both screens. Then
`platform::present()` copies that data to the hardware in the vertical blank (VBlank). The renderer
makes no hardware calls, so the tests check its output on the PC, and the PC host draws the same
`DisplayState` through a software model of the DS's display.

## The VRAM recipe

The DS has 656 KB of video memory (VRAM) in nine banks, A to I. Each bank is mapped to one use at a
time, such as main engine backgrounds, sub engine sprites, 3D textures, or extended palettes. A
**VRAM recipe** is the nine bank settings, as data. The built-in recipes are "2D", which gives each
engine 128 KB of background memory, and the 3D recipes, which take banks A to D for textures and
give 2D less. A game may write its own recipe in project.json or a scene file, and
`recipeProblem` checks it against the hardware's rules and gives a reason when it refuses.

`platform/vram_recipe.h` is the only file that names bank letters. Everything else asks
`assignVram()` in its own terms, for example how many bytes of sprite memory the main engine has,
or whether BG2 has an extended palette slot. Only `platform/nds/` turns a recipe into register
values. A recipe change maps the banks again, empties both engines' sprite memory and lays both
screens out again, and each owner of something in VRAM uploads it again through
`render/textures/screen_plan_change.h`. The change runs at the end of a frame, under a transition
that covers the screen.

## The screen plan

The **screen plan** (`platform/screen_plan.h`) says what each of a screen's four background layers
is for. Each layer has one role:

| Role | Layers | What it shows |
|---|---|---|
| Off | any | nothing; its memory goes to the others |
| Debug | BG0 or BG1 | `debug::printAt`'s text |
| Labels | BG0 or BG1 | every `Label` on the screen, at most one such layer |
| Image | BG2 or BG3 | 8x8 tiles of 256 colours, turned and scaled: `Background2D`, `TileMapLayer`, `Keyboard` |
| Bitmap | BG2 or BG3 | a 256x256 picture with a colour index per pixel: large art, `CanvasTexture` |
| Camera | BG2 or BG3, main engine | a DSi camera's live picture, 256x192 with a 15-bit colour per pixel |
| 3D | BG0, main engine | the 3D picture, which costs no background memory |

Image, Bitmap and Camera layers have names, and nodes pick their layer by name (`layer`). The project's
`"screenPlan"` is the default, a scene file may carry its own, and `SceneStage::setScreenPlan`
changes it in the middle of a scene under a transition. `layoutVram()` places everything in the
engine's background memory in 16 KB blocks. Block 0 holds the debug text's tiles and the small maps,
labels take 32 KB, each bitmap 64 KB, the camera's picture 96 KB, and the image tile pool gets the blocks left at the end, up to
1024 tiles. A plan that does not fit, such as two bitmaps with text on, is an error with the reason.

The camera's picture arrives in RAM and is copied to the layer in VBlank, which takes 1.5 ms on a DSi
for each new picture. The camera could write straight into video memory instead, but that takes a second
128 KB bank, which 3D textures or the other screen would have to give up, and scripts that read the
picture would read it from slower memory. The price is that labels don't fit on the camera's screen:
text over the picture is a `WorldLabel2D`.

The build looks for a Camera layer in the project's and the scenes' screen plans. A game with one reserves
192 KB of RAM for two pictures when it starts on a DSi: one being shown and one arriving. On a DS it
reserves nothing. A `Background2D` shows the picture as the texture `camera/live`.

The engines run in display mode 5, where BG2 and BG3 are rotation layers with 8-bit tiles and
extended palettes. The plan picks the mode, and mode 5 stays the only one until a role needs another.

## Sprites

Each frame the renderer goes through these steps for sprites:

1. Each screen's scroll comes from its camera. A sprite moves by the scroll times its factor, which
   is 0 under a `CanvasLayer` and a `Parallax2D`'s `scrollScale` under one.
2. It collects every visible `Sprite2D` (and `TextureButton`, `TextureProgressBar`, `WorldLabel2D`) that has a
   texture, with its `zIndex` added up through its ancestors. A node with `ySortEnabled` has its
   children walked in order of their y position, equal y in tree order. Each child's y is read once
   into a key that also holds its place among its siblings, and the keys are sorted in place
   (`std::stable_sort` would take a buffer from the heap).
3. It sorts by z. The hardware draws the sprite with the lowest index in the object attribute memory
   (OAM, the sprite list) on top, so higher z goes first, and for equal z the later node in the walk
   goes on top. Each sprite's hardware priority comes from its z compared with the z of
   what the image layers show.
4. For each screen, it skips sprites outside the screen. A turned or scaled sprite gets an affine
   matrix and double size, so its corners are not clipped, and identical matrices are shared.
5. Past the hardware limits, sprites beyond 128 per screen are dropped, and sprites beyond 32
   distinct matrices are drawn unturned. `RenderStats` counts both instead of failing.

All frames of a texture stay in VRAM while the texture is in use, so changing a frame only changes
a tile number in OAM. Each texture has one palette. A texture with up to 15 colours is 4 bits per
pixel (4bpp) and uses one of the 16 normal sprite palettes. A texture with more is 8bpp and uses an
extended palette of 256 entries. Palette slots are counted per screen and shared by identical
palettes. A `modulate` tint never edits a shared palette. It uses a tinted copy
(`render/2d/palette_tints.h`, 16 slots per kind and screen). A sprite with its own translucency
becomes a bitmap sprite (`render/2d/bitmap_sprites.h`), 2 bytes a pixel with the tint baked into the
pixels, because the hardware gives normal sprites one alpha per screen.

## Backgrounds and text

Per screen and image layer, the renderer shows the last `Background2D` or `TileMapLayer` in the tree
that overlaps the screen. It keeps a window of the 33x25 cells the screen sees, plus a fine scroll of
0 to 7 pixels and a matrix for turning and scaling. An unturned image that crosses into another cell
writes only the column or row entering the window, about 130 µs in melonDS. Another picture, a jump, or a
turned image crossing a cell rebuilds the window, about 2.3 ms for a tile map. When animated tiles show their
next frame, the renderer draws those tiles again and nothing else. The window carries a version
number, so the platform copies it into VRAM only when it changed.

Art with more than 1023 distinct tiles becomes a bitmap of at most 256x256 and 224 colours. All
bitmaps share those 224 colours, the entries of the background palette that text leaves free
(`render/textures/bitmap_palette.h`), and only changed rows are copied. A map layer wider or taller
than 64 cells is streamed from the ROM in chunks of 32x32 cells (`render/2d/map_chunk_cache.h`),
which the renderer prefetches as the camera moves.

### Maps that change

A `TileMapLayer` with `changeableCells` copies its map's cells into scene memory as it enters the tree, 2
bytes a cell, and `map()` returns that copy. The renderer, collision, areas, and navigation all read cells
through `map()`, so none of them needs a second code path. The map in the ROM stays as it was made, and loading
the scene again brings it back. `makeEmptyMap()` gives the copy another size and keeps the tile set.

The copy lists its last 32 changes, as rectangles of cells (`render/2d/cell_changes.h`). Each reader keeps
the number of the last change it saw. The renderer writes the changed cells that are in the window, and a
navigation region updates their bits. A reader more than 32 changes behind rereads everything. The numbers
come from one count shared by all maps, so a new scene's map at a dead one's address is never taken for it.

Measured in melonDS with 16-pixel tiles: one or two changed cells take 34 to 52 µs to draw and 14 to 18 µs
in the navigation grid. Rereading everything takes 2.3 ms for the window and 3.4 ms for the grid of a 48x48
map. The showcase's `warren` scene digs a 48x48 map in 8 ms, and that whole frame takes 15.1 ms.

The copy of a streamed map holds only the cells that changed (`render/2d/cell_overrides.h`), 1024 of them in
6 KB of scene memory unless the `changedCells` engine limit says otherwise. The chunk cache writes them over
each chunk it reads from the card, so a cell in a loaded chunk costs the same to read as on a map that never
changes. The rejected alternative, looking each cell up in the table as it is read, would have slowed down
collision and drawing. A changed cell outside the loaded chunks is read from the table, and a navigation grid
can follow a change far from the camera without reading the card. When the table is full, `setCell()` returns
false and logs it once, because a player who keeps digging gets there in normal play.

The table is sorted by chunk. Changing a cell takes 13 µs in melonDS while the table is short, and at most
214 µs with 950 cells in it, when all of them move to make room. Reading a chunk from the card takes 1.3 ms
there. The showcase's `delve` scene digs through a 160x120 map with no dropped frame.

`storeChanges()` copies the changed cells into a `MapChanges<N>`, a member of the game's save struct: 4 bytes a
cell, with the map's name and size, so that changes of another map, or of this one after a resize, are refused.
Four bytes leave 16 bits for a cell's place, which limits the map to 65,536 cells. With 950 changed cells,
storing takes 2.8 ms and restoring 10 ms. A map in RAM finds its changes by comparing itself with the map in the
ROM. After `makeEmptyMap()` every tile counts as a change, so a generated level saves its seed instead.

A changeable layer inside a `ScenePool`'s scene takes new scene memory at every spawn, since that memory is
given back only when the scene ends.

Each `Label` is drawn into its own tiles on the Labels layer, and only when its text changes. The
debug text has its own layer and font. The text pipeline is described in the text walkthrough,
docs/learning/text.html.

## The compositor

The engines can change their registers between screen lines. The renderer builds a **line table**
for each screen, one entry per line holding the registers from 0x04000010 to 0x04000057 (scroll,
the placement of BG2 and BG3, window edges, blending and mosaic). An HBlank direct memory access
(DMA) channel per screen copies the next entry into the registers after each line. When nothing
varies from line to line, the registers are written once instead. `Renderer::composeLines` builds
the table last, in this order: the renderer's placement of each layer, the game's windows, the line
effects in tree order, and a transition's mask, which takes over the windows.

- **Windows** (`ScreenWindow`): a rectangle or ellipse (windows 0 and 1), or the shape of sprites
  marked `asWindow` (the object window). Each says which layers show inside it and whether effects
  apply. A screen has three, and extras are counted and left out.
- **Line effects**: a `LayerEffect` is a child of the layer or label it changes, a `ScreenEffect` a
  child of a `ScreenEnvironment`, and a `RawLineEffect` may set every register. `WaveEffect`,
  `PerspectiveEffect` and `GradientEffect` are built in, and a game derives its own.
- **Screen effects** (`ScreenEnvironment`, `render/2d/screen_effects.h`): brightness, fade, a tint
  over every palette, mosaic, the backdrop colour, and the echo, which blends each frame with a
  capture of the last and works on the main engine only.

## Decisions

**A look is set where it applies.** A look belongs to a node (properties, inherited by children),
to a screen (one `ScreenEnvironment` per screen), or to a line (effects attached to what they
change). When the hardware has a value once per screen but a node holds it, the frontmost node's
value wins, and the resource monitor counts the others. Every assignment comes from a plan the game
can override, and every level can be reached directly, down to `LineState` and `DisplayState`.

**A palette per texture.** Each texture keeps the colours it was drawn with, and 8bpp art gets 256
of its own. One shared palette for all sprites was the first version and was rejected because every
texture's colours had to fit 256 entries together, which limits the art of a whole game.

**The recipe and the plan are data.** Games choose how VRAM is split, and the engine checks the
choice. A fixed layout was rejected because every 3D recipe takes memory from 2D, and the right
trade depends on the game. The cost is that nothing may assume a bank or an address, and a change
uploads everything again, so it happens only under a transition.

**The renderer writes data, not registers.** `DisplayState` is the boundary between the engine and
the hardware. The tests check the renderer on the PC, and the PC host draws the same frame by
reading the registers back per line. The cost is one copy of each frame's state in RAM.

## Folders

- `duality/nodes/servers/renderer.*`: the 2D renderer and the line table
- `duality/platform/display_state.h`: what both screens show, and the register encodings
- `duality/platform/screen_plan.*`, `vram_recipe.*`: the layer roles and the bank assignments
- `duality/render/2d/`: bitmap sprites, tints, tile sets and maps, map streaming, screen effects, window masks
- `duality/render/textures/`: textures, palette slots, the bitmap palette, `screen_plan_change`
- `duality/render/text/`: fonts, labels, debug text
- `duality/nodes/2d/`: the node types that are drawn
- `duality/platform/nds/platform.cpp`: the registers, the VRAM copies and the line DMAs
- `duality/platform/pc/ds_display/`: the PC's model of the DS's display
