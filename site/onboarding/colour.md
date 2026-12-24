# Colour and palettes

*Example project: `examples/course/06-palettes`. [Try it](#try-it), at the end, says what to do with it.*

Paint a sunset as a smooth gradient, put it in a DS game, and the sky comes out in stripes. Give twenty
enemies twenty different tints, and a few of them show up in the colours they were drawn in, as if you'd
never tinted them.

The stripes are there because the DS has fewer colours than your art program. The missing tints have a
less obvious cause, which is that most pictures on the DS don't store colours at all. Both facts shape how
art for it is drawn.

## Fifteen bits

A DS colour is 15 bits, 5 each for red, green and blue. That's 32 levels per channel where your art
program has 256, and 32,768 colours in all. (The sixteenth bit of the two bytes is unused in a
palette, and means "drawn" in a {term}`bitmap sprite`, as chapter 5 showed.)

When duality's art import reads your image, it rounds every channel to the nearest of the 32
levels, so each DS level covers about 8 of your art program's. For bold pixel art in a dozen
colours you won't see a difference. Where you will see one is anywhere colours are close together.
Pick a picture and slide the contrast down:

<div data-widget="colour-depth">This demonstration needs JavaScript.</div>

The dark sky is a smooth gradient on the left, a new colour every few lines, and on the right it
has fallen into stripes, because a whole run of lines rounds to the same DS colour. That's called
{term}`banding`. The ball is the other way it shows up. Its six shades are each a few steps apart,
which looks fine at 8 bits, but neighbours land on the same 5-bit level and the shading loses its
edges. Raising the contrast fixes both, and so does drawing at the DS's levels from the start:
many pixel artists set their palette to steps of 8 (0, 8, 16, ... 248) so that what they see is
what the DS shows. duality doesn't {term}`dither` (scatter pixels of two colours to fake a third),
so if a gradient needs it, do it in your art program.

Rounding has a second effect that's easy to miss. Two colours that differ by less than a step
become one, so an image can have fewer colours on the DS than in your file. That matters because
the number of colours decides how the image is stored, and that's where palettes come in.

## Pixels are numbers

Chapter 3 introduced {term}`palettes <palette>`: most images on the DS store a small number for
each pixel, and the colour for that number is looked up in a list. A sprite or a background tile
comes in one of two sizes of number. With 4 bits per pixel ({term}`4bpp <bpp>`) a pixel can pick
from 16 entries, and with 8 bits (8bpp) from 256. Entry 0 always means transparent, whatever colour
it holds, so a 16-colour image really has 15 colours to draw with and a 256-colour image 255. The
4-bit form takes half the memory, which is why chapter 5's 8 by 8 sprite was 32 bytes.

Storing numbers instead of colours makes one thing nearly free. The four enemies below are drawn
from one image with one 16-colour palette. Click an entry in the palette and give it a new colour,
then try the buttons:

<div data-widget="palette-recolour">This demonstration needs JavaScript.</div>

A change to one entry recoloured every pixel holding that number on all four enemies at once,
and nothing but those two bytes was written. The pixels themselves never changed. That's how DS
and Game Boy games flash a sprite when it's hit (every entry white for a few frames), dress the
same sprite in two teams' colours, and make water flow or lights run by passing colours along a
few entries, a {term}`palette cycle`. The catch is the same fact turned round: everyone sharing a
palette changes together. Turn on the copy and only the left two follow your changes, because the
right two now point at a palette of their own. A copy takes a place in palette memory, and that
memory is small.

## Where palettes live

Chapter 3 gave each engine 512 bytes of palette memory for backgrounds and 512 for sprites, 256
colours each. 256-colour images can use the 256 as one palette, and 16-colour images use them as
16 palettes of 16, each sprite or tile choosing one. On top of that come the
{term}`extended palettes <extended palette>` in the small VRAM banks: 16 more palettes of 256
colours for sprites, and 16 for each background layer, so that 256-colour pictures can choose a
palette too.

duality gives every image its own palette. When the art import reads an image it collects the
colours of all its frames into one palette, sorted by colour, so two images drawn in exactly the
same colours end up with identical palettes. When the first sprite or layer using an image appears
on a screen, the image's palette takes a place in that screen's palette memory, a
{term}`palette slot`; images with identical palettes share one, and the slot is free again when the
last user leaves, just like the images in sprite memory. For each kind of picture a screen has

**16 palettes.**

That's 16 for 16-colour sprites, 15 for 256-colour sprites (duality keeps extended palette 0 for
textures your code draws, through `render::setPalette`), and 16 for the pictures on Image layers.
Labels have palettes of their own, and so do Bitmap layers (all bitmaps share 224 colours), so they
don't use any of these. And the count is per screen, like everything in chapter 2: the bottom
screen has its own 16 of each.

Sixteen different-looking sprites on one screen is more than enough for many games. It runs out in
two ways. One is variety: a screen with lots of kinds of enemies, pickups and effects, each drawn
in its own colours. When an image arrives and its kind has no slot left, the game stops with

```text
no free 4bpp sprite palette on the top screen: 16 textures with different colours are shown
```

The remedy is in the art. Images drawn from one shared set of colours (the same 15 for all the
enemies, say) have identical palettes and share a slot, whatever their shapes. The other way to
run out is tinting.

## Tints are palette copies

A node's `modulate` property is its tint, a colour that everything it draws is multiplied by. A PC's
graphics card does that multiplication for every pixel as it draws, but the DS's 2D engines can't
multiply a sprite's colours by anything. What they can do is look colours up in a
different palette, so that's how duality tints a hardware sprite: it makes a copy of the image's
palette with every colour multiplied by the tint, puts the copy in a slot of its own, and points the
sprite at it. Sprites with the same image and the same tint share a copy, and a tint that changes
every frame (a tween) keeps its copy and has it rewritten in place.

So every different tint on a screen uses up a slot. Say the hero, the coins and a green enemy take three
slots before anything is tinted. Thirteen are left, so thirteen enemies can each have a tint of their own.
The fourteenth has nowhere for its copy and is drawn in the image's own green. A new kind of creature would
stop the game at that point, because an image can't be drawn without its palette while a tint can be left
off. Put the enemies in two teams instead, one tint each, and any number of them need just two copies. That's the rule of thumb for tints on hardware sprites: a few tints shared by many sprites
cost almost nothing, and a different tint on every sprite won't fit. The resource monitor (F4 in
the PC host) counts the sprites and layers drawn untinted on each screen.

Two more things follow from tints being palettes. A tint can only multiply, so it can darken and
colour a sprite but never make it brighter than it was drawn, and a white hit flash on a hardware
sprite is a frame of animation drawn white rather than a `modulate`. (A sprite drawn as a quad
through the 3D engine, chapter 5's way round its limits, can be brightened.) And a tint on the
whole screen is cheap. A {doc}`ScreenEnvironment <../reference/screenenvironment>`'s `tint` doesn't
copy anything: duality writes every palette on the screen again through it, a few KB once, and
nothing per frame while it stays the same.

Palette cycles are cheaper still. An image's import settings can name a run of its colours that
turn round, and every frame duality rotates them in the image's slot, so water, lava or a glowing
edge animate without a single pixel being redrawn. Every user of the image animates in step,
because they share the palette.

## What art import does

Everything above starts when the game is built, when duality's art import turns each image in
`art/` into the form the hardware reads. For colour, it does four things:

1. Pixels less than half opaque become transparent, and the rest fully opaque, because a 2D
   sprite's pixel is either drawn or not. If any pixel was in between, you get a warning that
   names how many.
2. Every colour is rounded to 15 bits, over all of the image's frames.
3. The colours left become the image's palette, sorted, with entry 0 for transparent.
4. With 15 colours or fewer a sprite is stored at 16 colours, with up to 255 at 256 colours, and
   with more it's an error. A picture bigger than 64 pixels, which becomes a background image, is
   always stored at 256 colours.

The two messages you're most likely to meet look like this:

```text
art/ghost.png: warning: 212 semi-transparent pixels: sprites have no per-pixel transparency, so they became transparent (alpha < 50%) or opaque
art/sunset.png: error: 731 colours (after rounding to the DS's 15-bit colours); a sprite can have at most 255
```

The warning usually means soft edges or a shadow drawn with a brush. The pixels are still drawn,
just hard-edged, so either accept it or redraw the edge in solid pixels; see-through pixels need
the whole sprite to be see-through, which is chapter 7's subject. The error means a photo, a
painted picture or a gradient, and the fix is to reduce the colours in your art program (most
can convert to an indexed image of a chosen number of colours).

There's no setting that picks 16 or 256 colours for an image: the colour count decides, so the way
to get the cheaper form is to draw with 15 colours or fewer. Count them after rounding, since 17
colours in your file may be 15 on the DS, and remember that all of an animation's frames share one
palette, so a colour used in a single frame counts for the whole sprite.

The recipe matters here too. On the top screen, 3DBigTextures, 3DAllVram, 3DDual and 3DViewport leave
no bank for extended sprite palettes, so a 256-colour sprite there stops the game with a message
telling you to import it at 16 colours or choose another recipe. Every recipe that shows 3D also takes
the top screen's extended background palettes, as chapter 3 showed, and with them its Image layers. The
bottom screen loses one or both kinds under some of them as well.

## What you can change

- Your art decides most of it: how many colours an image has (15 or fewer for the 16-colour form),
  and whether images share their colours exactly (then they share a slot).
- `modulate` and `selfModulate` on {doc}`Node2D <../reference/node2d>` tint, and each different
  tint on a screen takes a slot. Share tints between sprites where you can.
- `tint` on {doc}`ScreenEnvironment <../reference/screenenvironment>` tints a whole screen without
  taking slots.
- An image's import settings, a file beside it named like it with `.import.json` (`art/water.png`
  and `art/water.import.json`), set its palette cycles:

  ```{code-block} json
  :caption: art/water.import.json

  { "cycles": [ { "colors": ["#1040a0", "#2060c0", "#4080e0"], "fps": 8 } ] }
  ```

  The colours are named, not numbered, because the import sorts the palette and your art
  program's order doesn't survive; a colour the image doesn't have is an error.
- `render::setPalette` sets the shared palette of textures your code draws.

## Try it

Open `examples/course/06-palettes`. The top screen shows one creature, drawn once in the art, four
ways: as drawn, in a red team's tint, in a blue team's tint, and with its belly cycling (a second
copy of the image, whose import settings add the cycle). Press A to flash the red one darker and
back with a tween, and watch the other red ones stay as they are, because during the tween its tint
is different and it gets a copy of its own. Then press Up to add creatures in new tints, one at a
time, and keep an eye on the bottom screen, which counts the 16-colour palettes in use and the
sprites drawn untinted. Somewhere past a dozen the new ones come out in their original colours.
Down takes them away again.

Every number in this chapter, with where it comes from, is on [Numbers and sources](numbers.md).

Next, how all these layers and sprites are put on top of each other, and what it takes to see
through one.
