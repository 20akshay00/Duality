# Pictures for your game

Put a picture in your game's `art/` folder and it's part of the game. You use it by its name, which is its path
without `art/` and without the ending, so `art/ui/heart.png` is `ui/heart`. duality reads PNG files and Aseprite's own
files (`.aseprite` or `.ase`).

You can also drop files from your file manager onto the editor, which copies them into the right folder. When you save
a picture again in your drawing program, the editor shows the new one, and the next Play has it.

## Small pictures and large ones

The size of a picture decides what the DS can do with it.

| Picture | Becomes | Shown by |
|---|---|---|
| up to 64x64 pixels | a sprite, which moves, turns, and scales freely | {doc}`Sprite2D <../reference/sprite2d>` |
| wider or taller than 64 | a background, one large image on a layer | {doc}`Background2D <../reference/background2d>` |

For a sprite, drag the picture from the FileSystem panel onto a node in the Scene panel, and the editor adds a
Sprite2D with it. For a background, add a Background2D yourself and choose the picture as its `texture`.

The DS has sprites in twelve sizes: squares of 8, 16, 32, and 64 pixels, and the rectangles 16x8, 32x8, 32x16, 64x32,
8x16, 8x32, 16x32, and 32x64. A picture of any other size is placed in the middle of the next one that holds it, and
the empty space around it takes memory too. A 33x33 picture takes as much as a 64x64 one, four times what a 32x32 one
does.

The two screens are 256x192 each, so that is the size of a picture that fills one. Draw at the size you want to see.
One pixel in the file is one pixel on the DS, and pixel art that is scaled up in the file wastes both.

## Several frames in one picture

A character needs more than one picture. Draw them side by side on a sheet, each in a cell of the same size. The
knight from [Toy Theatre](../tutorial-scrolling/index.md) is one PNG of 160x32 pixels with five cells of 32x32:

![Five cells side by side: the knight standing, three steps of a run, and a jump](media/art-sheet.png)

By itself that picture is wider than 64 pixels, so it would become a background. A small text file beside it, with the
same name and the ending `.import.json`, says how to cut it:

```{code-block} json
:caption: art/actor.import.json

{ "frameSize": [32, 32] }
```

Now `actor` is a sprite with five frames, counted from 0, left to right and then down. A script chooses one with
`sprite->frame = 4`. [The actor's chapter](../tutorial-scrolling/actor.md) uses them for running and jumping.

Each side of a cell is 8, 16, 32, or 64 pixels, and the sheet's width and height have to be multiples of the cell's.

## Animations from Aseprite

With an Aseprite file you don't need a sheet or a script. Save the file itself in `art/`, with its frames and tags:

1. In Aseprite, give each animation a tag, such as `Idle` or `Run`, and set how long each frame lasts.
2. Save the file into your game's `art/` folder.
3. Add an {doc}`AnimatedSprite2D <../reference/animatedsprite2d>` and choose the file as its `texture`.
4. Set `animation` to the tag's name.

It plays with the times from the file. A script switches with `sprite->play("Run")`. A file with several frames and no
tags has one animation, called `default`. If it also has several layers, each top-level layer becomes an animation
with the layer's name, so tag the frames if your layers are only parts of one drawing.

Hidden layers are left out. Aseprite's tilemap layers can't be read yet, and the build says so.

## Colours

The DS shows 32 levels each of red, green, and blue, where your drawing program has 256. duality rounds every colour
to the nearest one it can show, so two that are almost alike may become the same.

What counts is how many different colours a picture uses, all its frames together:

- A sprite with up to 15 takes half the memory of one with more.
- No picture can have more than 255.

A photo or a smooth gradient goes over 255 quickly. Reduce its colours in your drawing program, where you can see the
result. In Aseprite that is Sprite > Color Mode > Indexed.

## Soft edges

On a sprite or a background a pixel is there or it isn't. A pixel that is less than half opaque disappears, and the
others become solid. Anti-aliased edges, shadows, and glows come out wrong:

![A moon three times: with a soft glow, with the glow turned into a hard ring, and with a glow made of dots](media/art-soft-edges.png)

On the left is a moon as painted, with a soft glow. In the middle is what the DS shows. On the right the glow is drawn
as dots that thin out, with no half-transparent pixels, and the DS shows it as it is.

Turn off anti-aliasing for your brush, and draw with a hard pencil. The build warns you when a picture has
half-transparent pixels. A whole sprite can still be see-through, with its `modulate`.

## Large pictures

The DS stores a background as tiles of 8x8 pixels and keeps each different tile once, even if it appears mirrored. A
screen has room for 1023 of them, shared by all the pictures on it. The painted cloth behind Toy Theatre's stage is
512x192, which is 1536 tiles, but only 228 of them are different, because so much of it is plain sky.

Flat areas and repeated patterns keep the number low. Noise, dithering, and photos push it up, since hardly any two
tiles are alike. A picture of one screen always fits by itself, with at most 768 tiles, but two detailed ones on the
same screen may not.

For a level longer than a few screens, draw the tiles and build the level from them in Tiled, as [Toy Theatre's first
chapter](../tutorial-scrolling/stage.md) does.

## Seeing what a picture costs

Select a picture in the FileSystem panel. The Inspector shows what it became, its size, how many colours, frames, or
different tiles it has, and how much of a screen's memory it takes. It also points out waste, such as a sprite that is
mostly empty space, or one that would take half the memory with fewer colours.

## Other import settings

The `.import.json` file can say more than `frameSize`:

| Setting | What it does |
|---|---|
| `"progressFrames": 17` | Cuts one picture of a full bar into 17 levels, from empty to full, for a {doc}`TextureProgressBar <../reference/textureprogressbar>`. |
| `"fill": "BottomToTop"` | The way that bar fills. Without it, `LeftToRight`. |
| `"ninePatch": [8, 8, 8, 8]` | Makes a panel of any size from one small picture, for a {doc}`NinePatchRect <../reference/ninepatchrect>`. The numbers are the margins that stay as drawn: left, top, right, bottom. |
| `"cycles": [{ "colors": ["#2060c0", "#4080e0"], "fps": 8 }]` | Lets these colours take each other's place, 8 times a second, for flowing water or running lights. |
| `"use": "3d"` | Makes a texture for 3D from the picture. `"both"` keeps the 2D form as well. |

## When the build refuses a picture

The message names the file and then says what is wrong:

| In Output | What to do |
|---|---|
| `1238 colours (after rounding ...); a background can have at most 255` | Reduce the picture's colours. |
| `1536 distinct 8x8 tiles; a tiled background can have at most 1023` | Make areas flatter or repeat more, or build the picture from tiles in Tiled. |
| `a sheet (frameSize 32x32) is one image whose width and height are multiples of its cell's` | Change the sheet's size to whole cells. Look for a stray column of pixels at its edge. |
| `unknown setting "framesize"` | Check the spelling, capitals included. The message lists the settings there are. |
| `another file is also named 'actor'` | Rename one. `actor.png` and `actor.aseprite` in the same folder have the same name in the game. |

If a sheet shows up as a background, its `.import.json` is missing or named differently from the picture.

The course explains [how sprites work](../onboarding/sprites.md), [how backgrounds do](../onboarding/backgrounds.md),
and [where the colours come from](../onboarding/colour.md).
