# Sprites

*Example project: `examples/course/05-sprites`. [Try it](#try-it), at the end, says what to do with it.*

Give a boss a turret that sprays bullets and it looks fine until the screen fills up. Then some of the
bullets point the wrong way, one blinks out now and again, and strips go missing from the boss behind them.
Your code is doing exactly what it did a minute ago.

What ran out is the hardware's room for {term}`sprites <sprite>`. Besides its four background layers, each
2D engine can draw small pictures anywhere on the screen, over or between the layers, and moving them costs
the processor next to nothing. duality's `Sprite2D` is one of these. They're very cheap as long as you stay
inside the hardware's limits, and there are four of them: how many sprites, how many can be turned, what
shapes they come in, and how much the engine can draw on one line.

## The sprite table

A 2D engine finds out what sprites to draw by reading a table, the {term}`OAM`, short for object
attribute memory ("object" is the hardware's word for a sprite). We met it in chapter 3 as one of
the two small memories that never move. It's 1 KB, and each of its entries describes
one sprite, with its position, its size and shape, where its image starts in sprite memory, which
palette it uses, its priority, and whether it's turned. That gives each engine

**128 sprites.**

That's per engine, so per screen, and 256 across both. Every frame, duality goes through the scene
tree, finds each visible `Sprite2D` that overlaps the screen, sorts them by `zIndex` and writes
the table afresh. A sprite off the screen doesn't get an entry, so a level can hold far more than
128 sprites as long as no more than 128 are on screen at once.

The order of the table matters too. Where two sprites overlap, the one with the lower entry number
is drawn in front, so duality puts the frontmost sprite in entry 0. When more than 128 sprites are
on screen, the ones past the end of the table have nothing to be drawn from. duality doesn't stop
the game over this. It leaves out the sprites furthest back and counts them, and the resource
monitor in the PC host (F4) shows how many were left out on each screen. A sprite that vanishes
now and then when the screen gets busy is the sign to look there.

## Turning and scaling

Notice what the entry doesn't hold, which is an angle. The hardware can turn and scale sprites,
but the numbers for that live elsewhere, in a 2x2 matrix that the sprite points to. A sprite drawn through such a matrix is called {term}`affine`, and the
table has room for only 32 matrices. They're squeezed into the spare bytes of the 128 entries,
four entries to a matrix, which is where the odd number comes from.

So each engine has 32 rotation settings, and they're shared. Any number of sprites with the same
angle and scale can use the same one, and duality works that out for you: two sprites with
identical rotation and scale get one matrix between them. When they run out, duality draws the
rest of the turned sprites upright (and the monitor counts those too).

That's what went wrong with the bullets pointing the wrong way. Here's the turret, each bullet a
sprite turned the way it flies. Start with 8 directions, then switch to any angle:

<div data-widget="rotation-settings">This demonstration needs JavaScript.</div>

With 8 or 16 directions every bullet flying the same way shares a setting, and 32 directions fill
the settings exactly. With any angle nearly every bullet needs one of its own, so after the 32nd
the rest point the wrong way. It's the oldest bullets that lose out, because the newest is in
front and duality hands the settings out from the front of the table. A game that needs any angle
at all can draw the turned bullet as animation frames instead (16 pictures of it, say), which costs
sprite memory but no settings. Flipping counts as
well in duality: a sprite with `scale.x = -1` takes a setting, though every sprite facing left
shares the same one.

One more detail shows up when a sprite turns. Its picture is drawn inside its box, and a square
turned by 45 degrees sticks out of the box at the corners, which would be cut off. So the hardware
can draw an affine sprite in a box twice as wide and twice as tall, its {term}`double size`,
and duality turns that on for turned and scaled sprites (except right at the bottom edge, where the
doubled box would wrap round to the top of the screen). That bigger box comes back to bite
us later, when we count what the engine can draw on one line. First, though, what goes in a box at
all.

## Twelve shapes

A sprite can't be any size. Its box is one of twelve shapes, from 8 by 8 to 64 by 64 pixels: four
squares (8, 16, 32 and 64 pixels a side), four that are wider than tall and four that are taller
than wide. A picture that isn't one of those sizes goes in the smallest shape that holds it, with
transparent pixels around it. A 40 by 40 picture, say, needs a 64 by 64 box, and more than half
of that box is padding. The hardware
still stores the padding, because it reads the image as a whole box, so a picture that's a few
pixels too big for one shape costs twice the memory of the next shape down. The other end has a
cost too. An 8 by 8 sprite at 16 colours is 32 bytes, but sprite memory is handed out in 128-byte
blocks, so it takes 128 bytes.

duality's art import makes these choices when it reads your image. It picks the box, and it picks
16 or 256 colours from how many colours the picture uses (chapter 6 is about palettes). A picture
bigger than 64 pixels in either direction can't be a sprite at all; the import turns it into a
background image for a `Background2D`. (A sheet of small frames in one big image is fine, once its
import settings give the `frameSize` to cut it by.) If you want something that big to move like a sprite, you
cut it into pieces that move together, or draw it on the 3D screen, which we'll get to at the end.

So every image takes some whole number of blocks. Where do the blocks come from?

## Where the images live

The images are in the engine's sprite memory, which comes out of the VRAM banks, so the
{term}`VRAM recipe` decides how much there is. With the default recipe each screen has 128 KB.
The recipes that show 3D have less to give. With the one called 3D the top screen has 64 KB, and with
3DBigTextures, 3DAllVram, 3DDual or 3DViewport only 16 KB. Some take from the bottom screen too, and
3DMultipass leaves it no sprites at all.

What matters most is that an image is paid for once, not once per sprite. A sprite's entry points
into sprite memory, and a hundred bullets can all point at the same bullet image. duality copies an
image in when the first sprite using it enters the scene tree and frees it when the last one
leaves. An animated sprite brings all its frames at once, in one piece, so changing `frame` or
playing an animation copies nothing; it just points the entry somewhere else.

That one piece is also the catch. Choose 16 KB, put the hero and the coins in the scene, take the
hero out, and then add the explosion:

<div data-widget="sprite-memory">This demonstration needs JavaScript.</div>

The explosion needs 12 KB in one piece, and there's 15.5 KB free, but the gap the hero left is at
the start and the coins sit right after it, so no single gap is long enough. The game stops with
duality's message, saying what it couldn't fit and how much was in use. Memory broken into gaps
like that is called {term}`fragmented <fragmentation>`. With 128 KB you'll rarely meet it, but with 16 KB it's worth
deciding which images are in memory together and loading the big ones first.

Images are copied per screen, as chapter 2 showed. A sprite's `screens` property says which
screens it may appear on, and its image goes into the sprite memory of each one, so a sprite that
can move between the screens (**Both**) pays for its image twice.

All of these limits can be counted before the game runs. The last one can't, because it depends on
where the sprites happen to be.

## Too many on one line

Like everything else in the 2D engines, sprites are drawn one {term}`scanline` at a time. While the
display is lighting one line, the engine prepares the next. It goes through the sprite table from
entry 0, finds every sprite that crosses that line, and draws their pixels for that line, and it
has a fixed amount of time to do it in. A sprite costs time by the width of its box, whatever is
in it, so transparent pixels cost as much as solid ones, and an affine sprite costs about twice as
much per pixel in its double-size box. When the time runs out, the rest of the table isn't drawn
on that line.

How much time is there? GBATEK only documents it for the Game Boy Advance, whose sprite hardware
the DS's grew out of. There, a line has 1210 cycles; a sprite costs its width in cycles, or 10
plus twice the width of its doubled box when it's turned or scaled. The DS's own figure isn't
written down anywhere, so we measured it on a DSi with this chapter's example project:
**(measurement pending)**. By those numbers 128 sprites 8 pixels wide fit on a line easily, 18 of
64 pixels do, and a turned 64-pixel sprite costs 266 cycles, so only 4 of those would.

Below is a game screen drawn the way the engine draws it, line by line, with the sprites taken in
table order until each line's time runs out, and each line's total in the graph beside it (using
the Game Boy Advance's numbers until the DS's are measured). The enemies and the turning boss fit.
Now make the enemies spin:

<div data-widget="line-budget" data-budget="1210">This demonstration needs JavaScript.</div>

Spinning, each enemy is affine in a 64-pixel box and costs 138 cycles instead of 32, so a row of
eight takes most of a line and the boss behind it loses horizontal strips wherever a row crosses
it. The boss isn't gone from the screen, only from the lines where too much meets, and as the
rows bob up and down the missing strips move with them, which on a real screen looks like
flicker. Take enemies away until the graph stays under the line, and you've found what this
screen can afford.

Because duality puts the frontmost sprites first in the table, the ones that go missing are the
ones furthest back, which is usually what you'd choose. (GBATEK also warns that sprites off the
screen can use up a line's time; duality never gives those an entry, so they can't.) Nothing warns
you about this limit, though. The PC host draws every sprite in the table, and emulators may too,
so the only way to see it is on a DS. The practical rule is to keep wide and turned sprites from
lining up: a row of sixteen 32-pixel enemies is fine, while a row of big turned bosses isn't.

## When 128 isn't enough

The hardware has two more ways to draw a sprite, and duality uses both when a plain sprite can't do
the job.

The first is the {term}`bitmap sprite`. Its image isn't palette numbers but colours, 15 bits each
plus one bit for transparency, so it needs no palette, and it can be see-through at a level of its
own. Ordinary sprites can be see-through too, but a screen blends all of them at one level (chapter
7 has the details). So when see-through sprites on a screen differ in opacity (their `modulate`
alpha), duality draws the ones at another level than the screen's as bitmap sprites, up to 32 per
screen. The price is memory, since two bytes a pixel is four times what a 16-colour image takes,
and duality makes that copy in sprite memory beside the image itself.

The second needs the 3D engine. On the screen showing 3D (which takes one of the 3D recipes from
chapter 3), duality can draw a sprite as a flat square, a quad, with the 3D engine instead of the 2D
one. A quad has none of the limits in this chapter. There's no table of 128, no 32 settings, no
twelve shapes or 64-pixel limit, and every quad can have its own tint, opacity and angle. It costs
the 3D engine's budget instead (2048 polygons a frame, and texture memory), and all quads share
the 3D layer's single place among the background layers. A sprite's `drawAs` property chooses.
With **Auto**, the default, duality draws a sprite as a quad only when a hardware sprite would need
a workaround: tinted, see-through, bigger than 64 pixels, turned after the 32 settings are gone,
past the 128th, or behind another quad. Chapter 8 is about the 3D engine itself.

## What you can change

Most of the time you don't change anything, because duality fills the table, shares rotation
settings and loads images by itself. When a screen gets crowded, these are the controls:

- `zIndex` on {doc}`Node2D <../reference/node2d>` decides what's in front, so it also decides
  which sprites are left out past 128 and which go missing first on a crowded line.
- `screens` on {doc}`Sprite2D <../reference/sprite2d>` decides where an image is copied; leave
  it at one screen unless the sprite really crosses over.
- `drawAs` on the same page decides between a hardware sprite and a quad on the 3D screen.
- Your art decides the size and colours. A picture that fits a smaller box, or uses 15 colours
  instead of 16, can halve its memory (one of a 16-colour palette's entries is transparent, so 15
  is the most a 16-colour sprite can show).
- The VRAM recipe in **Project settings** decides how much sprite memory each screen has.

## Try it

Open `examples/course/05-sprites` and run it on a DS, a DSi or a 3DS (the line limit doesn't show
in the PC host, and perhaps not in an emulator). The top screen is a comb, sprites side by side on
the same lines, each showing a 2-pixel bar, so the bars count the sprites that were drawn. Press
Up to add 16 at a time and watch the comb stop at 128 while the bottom screen counts the ones left
out. Then press A to make the sprites wider: they show the same bar, but the comb gets shorter,
because wide sprites use up the line's time sooner. B mirrors them, which makes them affine, and
the comb shrinks again. Right and Left add or remove one sprite, to find exactly where it stops.

Every number in this chapter, with where it comes from, is on [Numbers and sources](numbers.md).

Next, the colours all these pictures are painted in, and the palettes that hold them.
