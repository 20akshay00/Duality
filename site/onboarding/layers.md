# Layering, transparency and windows

*Example project: `examples/course/07-layers`. [Try it](#try-it), at the end, says what to do with it.*

Make a ghost see-through and float it over a row of coins. You'd expect to see the coins through it, a
little faded. On the DS they vanish while the ghost is over them and come back when it has passed.

On a PC the coins would show, because a PC paints a scene from back to front, and each see-through pixel is
mixed with whatever was painted before it. The DS has nothing to paint into. Chapter 2 showed a 2D engine
building each line as the screen is lit, picking for each pixel the thing in front, and this chapter is
about how it picks: what decides in front, what it takes to see through something, and the few ways to
change the picture after it's been put together. Each turns out to be a single setting for the whole
screen, and that explains most of what duality does with `modulate` and `zIndex`.

## Four priorities

Every background layer has a {term}`priority`, a number from 0 to 3, and so does every sprite. Lower
is in front. When a sprite and a layer share a priority the sprite is in front, and between two
layers at the same priority the lower-numbered layer is in front, BG0 before BG1 and so on. That's
the whole sorting system, four numbers for everything on a screen.

Remember duality's layers from chapter 4. BG1 holds every `Label`, at priority 0, so text is in front
of everything. The two image layers, Front and Back, sit at priorities 1 and 2, and each sprite gets
1, 2 or 3 depending on where its `zIndex` falls against the `zIndex` of what the two layers show: in
front of both, between them, or behind both. So a higher `zIndex` is in front, as long as
what you're sorting against is a whole layer. Between sprites the hardware doesn't look at the
priority at all, only at the order in the sprite table, which is why chapter 5's renderer puts the
frontmost sprite in entry 0. (Get that order wrong and a sprite behind a layer can cut a hole in a
sprite in front of it; keeping the table sorted avoids that.)

A whole layer at one priority is the catch. Here's a path between two trees, seen from above, with
the grass and the trunks drawn on the Back layer and the treetops on Front. Walk the character up
past the left trunk:

<div data-widget="layer-order">This demonstration needs JavaScript.</div>

Below the trunk's foot it looks right, and above it the character should disappear behind the trunk
but stays in front of it, because the trunk is part of a layer whose priority is the same on every
pixel. No `zIndex` fixes that, since the character can only go in front of the whole Back layer or
behind all of it, and behind it means behind the grass too. The way out is the last button. Things a
character walks both in front of and behind (trunks, posts, the bottom of a wall) become sprites, and
a node with `ySortEnabled` orders its children by how far down the screen they stand, so whoever is
lower is in front. A {doc}`TileMapLayer
<../reference/tilemaplayer>` can place them for you from a Tiled object layer. What stays on the
layers is what's always behind (the ground) or always in front (treetops, roofs).

So much for what's in front. Can anything be partly in front?

## Seeing through

Chapter 6 showed that a sprite's pixel is either drawn or not. Being see-through is a separate unit
at the very end of each engine, the colour effect, and each engine has exactly one. It does one of
three things to the finished picture: blend, brighten or darken.

To blend, it's given two sets of layers. The first set is what's see-through, the second is what may
show through it, and sprites count as one layer in both. Wherever the front pixel belongs to the
first set and the pixel right under it to the second, the two are mixed: a number of sixteenths of
the front colour plus a number of sixteenths of the one behind, so 17 levels from invisible to solid.
That's {term}`alpha blending`, and three things follow from how it's built. Only two pixels are mixed,
the front one and the one directly under it, never a third. All sprites are merged into one layer
before the mix, so a see-through sprite over another sprite shows the layer under both. And the two
sixteenths are one setting for the screen:

**One blend level per screen.**

duality turns `modulate`'s alpha into that level (alpha × 16 / 255, rounded), and has to choose
one per screen. The frontmost see-through sprite's level wins, or, without one, the frontmost
see-through layer's. Any other see-through sprite becomes a {term}`bitmap sprite`, the kind from
chapter 5 that carries its own level and costs two bytes a pixel, and a see-through layer at another
level is drawn at the screen's. Drag the ghost over the coins and down to the lake, then change the
three sliders:

<div data-widget="translucency">This demonstration needs JavaScript.</div>

The coins under the ghost didn't fade, they vanished, because the ghost was mixed with the sky
behind them. The lake took the ghost's level instead of its own, and under the ghost it went solid,
since only the ghost and the water were mixed and the sand didn't get a share. Switch to the PC to see
what you probably expected. None of this matters for a single see-through thing on a screen, which is
the usual case (a ghost, a shadow, a window pane). It matters when you design a scene around several,
and the resource monitor (F4 in the PC host) counts the sprites and layers drawn at another level. One
more rule for Labels: they share BG1, so they're see-through only when every Label on the screen is.

The dim slider is the next subject, and it shows the last rule already. The colour effect does one
thing at a time, so with the screen dimmed the lake went solid. The ghost still blends, because the
hardware blends a see-through sprite in any mode, but a blended pixel skips the dim and the ghost
glows in the dark.

## Fading

Instead of blending, the colour effect can move chosen layers towards white or black, again in 17
steps. duality gives it to {doc}`ScreenEnvironment <../reference/screenenvironment>` as `fade`, from
-16 (black) to 16 (white). It fades images, sprites and the {term}`backdrop` (the colour where
nothing is drawn) but leaves Labels out unless `fadeLabels` is on, so a pause menu's text stays
readable over a darkened game.

Behind the colour effect there's one more stage, the {term}`master brightness`, which moves the whole
finished picture, text and all, towards white or black. That's `brightness` on the same node. It's
separate hardware, so it combines with everything above, and a scene change's
`Transition::fade(20)` uses it to take the screen to black, swap the scene while nothing shows, and
bring it back.

Both go only towards white or black. Fading to red would mean rewriting every palette on the screen
each frame, which is what `tint` does once (chapter 6), and why duality has no fade to a colour. Both
are registers written once a frame, so they cost the processor nothing, and a tween on `fade` or
`brightness` is as cheap as an effect gets.

## Windows

The last piece of the compositing hardware decides what shows where. A {term}`window` is a
rectangle on the screen, and each engine has two of them, plus a third whose shape is made of
sprites: every sprite marked as a window adds its opaque pixels to the {term}`sprite window` instead
of being drawn. That gives a screen four regions, inside each window and outside all of them, and
each region has its own rule: which layers show there, whether sprites show, and whether the colour
effect applies. Where windows overlap, window 0 wins over window 1, and window 1 over the sprite
window. A window is at most 255 pixels wide, one short of the screen.

That's enough for a lantern in a cave. A {doc}`ScreenWindow <../reference/screenwindow>` follows its
parent like any node, so put one on the player with the shape `Ellipse` and its `insideEffects` off,
and a ScreenEnvironment's `fade` darkens everything but the lit part.

![The example's garden at night: a round light follows the walker, and the tree and the river are dark](media/window-lantern.png){.ds-screens}

A third lantern would stay dark. A screen has two windows you can shape, duality gives them to the
first two ScreenWindows in tree order, and the rest are left out and counted by the resource monitor
(as "windows left out") instead of stopping the game. Shape `Sprites` is the other way. One sprite
window serves every sprite drawn as a window (a `Sprite2D` with `asWindow`), so any number of lights
fit, each the shape of a sprite and at most 64 pixels across.

The rule per region is what makes windows more than lights. Show only the Front layer inside a
rectangle and you have a lens that sees through walls; hide the sprites outside one and you have a
split screen. And scene transitions use them. An iris or a wipe is two windows that hide everything
inside them while the effect runs, so a ScreenWindow is left out for those frames and comes back
after.

The windows' edges are where this chapter gets interesting, though. A rectangle in the hardware has
straight sides, and yet `Ellipse` is a shape and an iris is a circle.

## Blocks

First, a smaller effect, since it lives in the same corner of the hardware. {term}`Mosaic <mosaic>` draws a
layer or a sprite in blocks of 1 to 16 pixels, each block the colour of its top-left pixel, for a
pixelated dream or a teleport. Each engine has one block size for layers and one for sprites, and each
layer and sprite chooses whether it takes part. duality's `mosaic` on {doc}`Node2D
<../reference/node2d>` asks for a size; when two sprites on a screen ask for different sizes, both get
the larger. `mosaic` on a ScreenEnvironment pixelates the whole screen, and `Transition::mosaic`
pixelates the old scene away.

## One line at a time

Every setting in this chapter, and the scroll and turn of the layers from chapter 4, is a
{term}`register`, and duality writes them once a frame in the V-blank. But the screen is drawn a line
at a time, and between two lines the hardware pauses for as long as drawing 99 more pixels would
take. That pause is the {term}`H-blank`, and a register changed during it applies from the next line
on. Nobody can change registers 192 times a frame by hand, but the {term}`DMA` unit can, because it
can be told to copy a few words every H-blank, without the processor.

So duality keeps a line table for each screen, one entry per line with every compositing register
in it, and an H-blank DMA copies line 1's entry before line 1 is drawn, line 2's before line 2, and so
on. Each line can then have its own scroll, its own turn and scale, its own window edges, its own
blend level and its own backdrop colour. A window whose edges change on every line can take any shape
that is one span per line, which is how `Ellipse` and the iris work.

A {term}`line effect` is duality's way of filling the table. It's a node whose `line()` runs once for
each of the 192 lines before the frame is drawn and changes that line's entry. The built-in ones are
{doc}`WaveEffect <../reference/waveeffect>`, which shifts each line of a layer by a sine wave,
{doc}`PerspectiveEffect <../reference/perspectiveeffect>`, which makes each line show one row of the
layer's image further away the closer it is to the horizon, so the image lies flat like a floor, and
{doc}`GradientEffect <../reference/gradienteffect>`, which gives each line its own backdrop colour.
Point at the screen to see each line's entry, and switch between the two:

<div data-widget="line-effects">This demonstration needs JavaScript.</div>

The water ripples and the boat on it doesn't. The floor turns and rushes past and the flag stays where
it was. Sprites come from the sprite table, and the table isn't rewritten between lines, so a line
effect moves layers only; a game that wants a boat to bob or a flag to sit on the floor moves the
sprite itself. The other limit is that a line is the smallest unit: nothing can change partway along
a line, and no effect can read pixels. What's left is still a lot. It's the closest the DS has to a
shader, one small program per line where a graphics card would run one per pixel.

The cost is small but real. Each effect's `line()` runs 192 times a frame per screen on the ARM9, so
it should be a few operations, and the DMA copies 13 words a line (18 when blending or the window
rules change by line too). Only one screen at a time can have a backdrop per line, because that needs
one more DMA channel and only one is free; the other screen's gradient is left out and counted.
(Whether the 18-word copy fits in an H-blank on a real DS is still to be checked.)

## What you can change

- `zIndex` on {doc}`Node2D <../reference/node2d>` and on the layers' nodes places a sprite in front of,
  between or behind the image layers; `ySortEnabled` orders sprites by their feet. Things that are both
  in front of and behind a character should be sprites.
- `modulate`'s alpha makes a sprite or layer see-through. Keep the see-through things on a screen at
  one level where you can, and don't rely on seeing one sprite through another.
- {doc}`ScreenEnvironment <../reference/screenenvironment>`: `fade` and `fadeLabels` for the colour
  effect, `brightness` for the whole screen, `mosaic`, `backdrop`. Tween them.
- {doc}`ScreenWindow <../reference/screenwindow>`: `shape` (`Rect`, `Ellipse`, `Sprites`), `size`, and
  the Inside and Outside rules. Two shaped ones per screen; sprites drawn as windows with `asWindow` on
  {doc}`Sprite2D <../reference/sprite2d>`.
- `mosaic` on Node2D, for a node and its children.
- Line effects as children of what they change: `WaveEffect` and `PerspectiveEffect` under a
  `Background2D` or `TileMapLayer`, `GradientEffect` under a ScreenEnvironment. For your own, subclass
  {doc}`LayerEffect <../reference/layereffect>` or {doc}`ScreenEffect <../reference/screeneffect>` in a
  script.
- Scene changes take a transition: `Transition::fade`, `iris`, `wipe`, `mosaic`, `slide`.

## Try it

Open `examples/course/07-layers`. The top screen is a garden with a tree and a river, and the D-pad
walks a character round it. The ground and the trunk are one picture on the Back layer and the
tree's crown another on Front, and the character's `zIndex` puts it between them, so it goes under
the crown and over the trunk. Walk up behind the trunk and you'll meet the first demonstration's
problem in a real game. A ghost drifts back and forth over a row of coins; press B to make it
see-through, and the coins it crosses disappear instead of showing through. Press A for night. A
tween takes the ScreenEnvironment's `fade` down to dark, and an `Ellipse` window on the character
keeps a circle of light round it. The river ripples all the while, because a WaveEffect moves only
its lines. Y puts lanterns on the ground, each with a window of its own. The first lights up, and
the second stays dark, since it would be the screen's third shaped window. The bottom screen shows
this chapter's counts: things drawn at another level, bitmap sprites, and windows left out.

Every number in this chapter, with where it comes from, is on [Numbers and sources](numbers.md).

Next, the main engine's other half: the 3D engine, and how its picture becomes one more layer.
