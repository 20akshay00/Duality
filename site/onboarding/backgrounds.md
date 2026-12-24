# Backgrounds and tile maps

*Example project: `examples/course/04-backgrounds`. [Try it](#try-it), at the end, says what to do with it.*

A level in a DS platformer can be ten screens wide and still take less video memory than one painted title
screen. The size of a picture hardly matters here. What matters is how often it repeats itself.

That follows from how the picture is made. As we saw in chapter 2, the 2D engines build the screen one
{term}`scanline` at a time while it's being sent to the display. For a background, that means
looking up, every 8 pixels along the line, which small square of pixels belongs there. That square
is a {term}`tile`, 8 by 8 pixels, and the table that says which tile goes in which place is the
{term}`map`. Almost every background on a DS is a map of tiles.

## Why tiles

A screen is 256 by 192 pixels, which is 32 by 24 cells of 8 by 8, so 768 cells. Stored as a
{term}`bitmap`, one byte per pixel for 256 colours, a full screen takes 48 KB. That's more than a
third of the 128 KB an engine usually has for all its backgrounds. Stored as tiles, each different
tile costs 64 bytes and each cell of the map costs 2 bytes more. A tile used in a hundred cells is
stored once.

So what a background costs is the number of different tiles in it. Pick a picture and click around:

<div data-widget="tile-map">This demonstration needs JavaScript.</div>

The level has 768 cells but only 41 different tiles, because most of it is sky, grass and dirt.
Click a cell of sky and a whole band of the screen lights up, all one tile. Make it two screens
wide and the count doesn't move, because the second screen repeats the first one's pieces. Now
drag the speckles up. Changing a single pixel in a cell makes that cell a tile of its own, and at
100% every cell is different, 768 tiles for one screen. The painting is like that from the start,
since smooth shading never repeats exactly.

A map entry also has two bits that flip its tile left to right or upside down, so a tile and its
mirror image can be stored once. Turn off "Mirrored tiles count as one" and the level needs 67
tiles instead of 41, because the sun and the clouds are symmetric and their halves are mirror
copies. duality's art converter always looks for mirrored copies.

## How many tiles

A map entry has 10 bits for the tile's number, so a map can name at most

**1024 different tiles.**

In duality, a screen's two picture layers share one pool of tiles, the {term}`tile pool`, and it
holds 1024. Tile 0 stays blank (it's what empty cells show), so pictures get 1023. That's the number
to think about when you draw a background, much more than its size. A level 2048 pixels wide made
of a few dozen tiles is cheap, and a single painted title screen uses three quarters of the pool.

duality tells you early when something doesn't fit. When the game is built, the converter counts
each image's tiles. An image with more than 1023 becomes a bitmap instead (if it's at most 256 by
256 pixels and 224 colours), and a bitmap needs a layer of its own, which we'll get to. Two images
that each fit but don't fit together on one screen can only be caught while the game runs, so the
game stops when the second one appears, with "image tiles full (bottom screen)" and the counts.

Which layers are those, though? The DS has four per screen, and they aren't all the same.

## Four layers, three kinds

Each 2D engine has four {term}`background layers <background layer>`, BG0 to BG3, drawn over each
other with the sprites among them. (Which one is in front is a setting, for chapter 7.) A layer is
one of three kinds:

- A {term}`text layer` scrolls, but can't turn or scale. Its map is 256 or 512 pixels on a side, and
  its tiles can have 16 or 256 colours. Despite the name, it shows any tiles, not only letters.
- An {term}`affine` layer can also turn and scale. Its map entries are a single byte, so it can name
  only 256 tiles and can't flip them.
- An {term}`extended layer` turns and scales too, with full 2-byte map entries (1024 tiles, flips,
  a choice of palettes), or holds a bitmap instead of tiles. The DS added this kind to the Game Boy
  Advance's design.

Not every layer can be every kind. One {term}`register` of the engine, a small piece of hardware
memory that the game writes a number to, picks a {term}`display mode`, and the mode fixes the kinds:

| Mode | BG0 | BG1 | BG2 | BG3 |
|---|---|---|---|---|
| 0 | text | text | text | text |
| 1 | text | text | text | affine |
| 2 | text | text | affine | affine |
| 3 | text | text | text | extended |
| 4 | text | text | affine | extended |
| 5 | text | text | extended | extended |
| 6 (main engine only) | 3D | off | one large bitmap | off |

On the main engine, BG0 can show the 3D picture instead in any mode.

duality uses mode 5 on both engines and never changes it. BG0 and BG1 are text layers, and duality
uses them for text, BG0 for debug text (`debug::printAt`) and BG1 for every `Label` on the screen.
BG2 and BG3 are extended layers. duality calls them image layers, and by default they're named
Front and Back. Every `Background2D` and every `TileMapLayer` goes on one of them, which is why any
of them can turn and scale.

So a screen has two layers for pictures, however many backgrounds you'd like to stack, and the classic
tricks work around that. To walk behind
a tree, put the ground and the trunk on Back, the treetop on Front, and the player sprite between
the two (sprites are chapter 5).

## Moving is free

Where a layer is on the screen isn't stored in its map or its tiles. It's a handful of registers
that the engine reads while it draws. A text layer has two, how far across and how far down the map
the screen starts. An extended layer has six. Four of them say how one step across the screen
moves through the map, which is a 2x2 matrix and is what turns and scales the layer; the other two
say where the screen's top-left corner falls in the map. Move the layer around and watch the
registers:

<div data-widget="bg-scroll">This demonstration needs JavaScript.</div>

Whatever you do with the sliders, those six numbers are all that change. The map, the tiles and
their pixels stay where they are, and the engine works out each pixel's place in the map as it
draws the line. The numbers are {term}`fixed point` with 8 bits after the point, the same idea as
duality's `fx12` from chapter 1, so 256 means 1.0. At 100% and no turn, PA and PD are 256 and PB
and PC are 0.

So in duality, moving a `Background2D`, or moving a `Camera2D` that looks at a tile map, costs a few
register writes a frame, however big the picture is. Setting its `rotation` or `scale` costs the
same. The matrix belongs to the whole layer, so everything on it turns together about one point.
duality turns a `Background2D` about its top-left corner, and to turn one about its middle you put
it under another node and turn that, as the example below does.

There's one catch. duality gives each image layer a map of 512 by 512 pixels in video memory, and a
level is often bigger. So duality copies into the layer's map only the part the screen can see, 33 by 25
cells. Whenever the view moves into a new
row or column of cells, that part is copied again, about 1.6 KB of map entries (more when the layer
is turned or zoomed out) and never any tile pixels. The rest of the map waits elsewhere. A small one is
in {term}`main RAM`. One wider or taller than 64 tiles (the map editor's tiles, often 16 pixels each) stays
on the card and is read in pieces as the camera comes near them. A wider level takes no more video memory and hardly any more time.

(The "Wrap around" switch shows something else the hardware can do, repeat the map past its edges.
duality's layers show one copy, unless you turn on a node's `repeat`.)

Tiles, maps and the text all have to live somewhere, and there isn't much room.

## Where the memory goes

With the default {term}`VRAM recipe` from chapter 3, each engine has 128 KB for backgrounds.
Everything in this chapter shares it: the font that debug text draws with, the tiles Labels draw
their text into, every layer's map, and the tile pool. Remember the {term}`screen plan` from the
error message in chapter 3, the list of what each of a screen's four layers is for? Now that you
know what the layers are, here's what the plan really does. It decides how the 128 KB is shared
out:

| What | Memory |
|---|---|
| The debug font and the maps | 16 KB |
| Labels | 32 KB |
| A second image layer's map | 16 KB |
| The image layers' tile pool | up to 64 KB, which is 1024 tiles of 64 bytes |
| Each Bitmap layer (256 by 256 pixels, a byte a pixel) | 64 KB |

The default plan is debug text, Labels and two image layers. Add up the first four rows and it uses the
whole 128 KB.

The pool never grows past 1024 tiles, because a map can't name more than that. Make BG3 a Bitmap and it
drops to 256 tiles, since the bitmap takes half the memory and the text keeps its share. Two bitmaps need
all 128 KB, so the text layers have to go. Some 3D recipes leave an engine less to share. At 64 KB,
Labels and two image layers no longer fit together. Below 48 KB there are no Labels at all, which is why chapter 3's example writes its report in debug text.

## Choosing the plan

You've already edited one plan, in a scene file in chapter 3's example. Most games never touch it.
When yours needs to, the game's own plan is in the editor under **Project settings**, **Screen
plan**, which writes it into `project.json`:

```{code-block} json
:caption: project.json

"screenPlan": { "BG0": "Off", "BG1": "Labels", "BG2": "Image Sky", "BG3": "Image Ground" }
```

An image or bitmap layer gets a name, and a node says which layer it's on by that name, in its
`layer` property (`"layer": "Sky"`). A node on a layer the screen's plan doesn't have isn't shown.
A scene can have its own plan (the canvas toolbar's **Scene** button: "This scene's own plan"), and code can change a
screen's plan for a while:

```{code-block} cpp
:caption: in any script

app::stage().setScreenPlan(Screen::Bottom, &plan, Transition::fade(10));
```

A new plan moves everything around in video memory, so the change happens under a transition, like
a scene change. The scene keeps running and nothing is loaded again.

The plan can only ask for what the recipe gives, and that's what chapter 3's error was about. An
Image layer needs {term}`extended palettes <extended palette>`, and the 3D recipes leave the main
engine's screen none. Its pictures go on a Bitmap layer instead, if there's memory left for one.

## Try it

Open `examples/course/04-backgrounds` and run it. On the top screen is a level made in Tiled, 2048
pixels wide, on the Front layer, over a sky on the Back layer. Hold Left and Right to scroll. The
labels say what each layer needs from the pool. The level's 6144 cells use 23 tiles and the sky's
768 cells use 39, so the screen needs 62 of its 1023.

The bottom screen is the other extreme. Its Back layer is a painting in which no two cells are
alike, 768 tiles, and a dial turns on its Front layer for 48 more (its left and right halves are
mirror images, so they share tiles). Hold Up and Down to scale the dial while it turns; nothing in video memory is written while
you do. If you run it on the PC (`run pc`), press F4 to see each screen's "Background image tiles"
in the resource monitor.

Then break it. Copy `art/backgrounds/plasma.png` to `plasma2.png`, give the Dial node
`"texture": "backgrounds/plasma2"` in `scenes/turn.scene.json`, build and run. The bottom screen now
needs 768 + 768 tiles, and the game stops with "image tiles full (bottom screen)". It has to be a
copy, because the same image twice on one screen is stored once.

Every number in this chapter, with where it comes from, is on [Numbers and sources](numbers.md).

Next, the other half of the picture: sprites, the 128 small images per screen that move on their
own.
