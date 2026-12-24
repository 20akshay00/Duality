# VRAM

*Example project: `examples/course/03-vram`. [Try it](#try-it), at the end, says what to do with it.*

Every background, every sprite and every 3D texture your game is showing sits in one small memory. It's
called {term}`VRAM`, short for video RAM, and the whole console has this much of it:

**656 KB.**

A single photo from a phone is several times bigger. A picture that fills one DS screen (256 by 192
pixels, two bytes a pixel) takes 96 KB, so VRAM would hold fewer than seven of them, for both screens and
3D together. Real games fit far more than that, because most of what's on a DS screen is built from small
reusable pieces, which is what the next few chapters are about. Before those, we need to know why the
display has a memory of its own at all, and how that memory is divided up.

The two 2D engines from the last chapter build their picture as the screen is drawn, one
{term}`scanline` at a time. For every line they fetch the pixels of each layer and each sprite on
it, sixty times a second, and they can't wait. If the processor were using the same memory at that
moment, the line would come out wrong. So the engines get their own memory, wired straight to them.

The processor can write into VRAM too, and that's how pictures get there. Your game's images are
stored in {term}`main RAM` with the rest of the game, and duality copies each one into VRAM when something
first needs it, for example when a `Sprite2D` (the node that shows a picture) joins the running scene. From
then on the hardware draws it on every frame with no work from the processor.

## Nine banks

Here's where the DS gets unusual. Those 656 KB are nine separate pieces, called {term}`banks <bank>`,
named A to I, and they come in four sizes:

- A, B, C and D are 128 KB each;
- E is 64 KB;
- H is 32 KB;
- F, G and I are 16 KB each.

A bank does nothing until the program gives it a job. One register per bank says who it
belongs to: the main engine's backgrounds, the main engine's sprites, the sub engine's backgrounds
or sprites, the 3D engine's textures, and a few more. A bank has exactly one job at a time, and
while it's the main engine's sprite memory, nothing else can see it.

The catch is that each bank is physically wired to only some of those jobs. Banks A and B can't
reach the sub engine at all. H and I can't reach anything but the sub engine. Only A to D can hold
3D textures. Click a bank and open its menu to see what it allows:

<div data-widget="vram-banks" data-recipe="2D">This demonstration needs JavaScript.</div>

What you're looking at is how duality sets the banks up when a game doesn't ask for anything else.
Each engine gets 128 KB of backgrounds and 128 KB of sprites, from the four big banks. The small
banks hold {term}`extended palettes <extended palette>`, which we'll come back to in a moment. Bank
E is left over (one of duality's screen effects borrows it).

Try changing a few. Give bank C to the main engine's backgrounds, and the sub engine has no
backgrounds left, because C was the only big bank wired to them. Look for textures in bank G's menu
and they aren't offered, because G can't hold them. Set bank A to 3D textures and the widget
refuses until another bank holds texture palettes (give E that job first), because the 3D engine
can't use one without the other. These are the hardware's own rules, and duality checks the same ones.

(The hardware would let the main engine have up to 512 KB of backgrounds and 256 KB of sprites,
as the last chapter said, but duality's layouts use at most 128 KB of each per engine.)

## Two small memories that don't move

Not everything the engines read lives in the banks. Each engine also has two tiny memories of its
own that are always there, whatever the banks are doing.

The first is {term}`OAM`, the sprite table. It's 1 KB, enough to describe 128 sprites (where each
one is, how big, which image, which palette). Sprites have their own chapter, so for now just
notice that the table and the sprite images live in different places. A sprite's image sits in
whichever bank holds the engine's sprites, and its line in OAM points to it.

The second is palette memory, 512 bytes for backgrounds and 512 for sprites. Every colour takes
two bytes, so that's 256 colours each, per engine. A {term}`palette` is a list of colours that
pixels refer to by number, so most images on the DS store a small number per pixel and look the
colour up here.

256 colours for every background on a screen isn't many. So the DS lets you add more palettes,
16 sets of 256 colours for each background layer and another 16 for sprites, and these extended
palettes don't fit in the fixed palette memory. They have to live in a bank, and only some banks
can hold them. In duality, an Image layer (a background showing a picture with its own colours)
needs them, and so does a 256-colour sprite. No bank for them means no Image layers on that
screen. That's the first thing 3D takes away, as we're about to see.

## The trade 3D makes

3D textures can only live in banks A to D. Those are also the four big banks that 2D was using,
and two of them, C and D, are the sub engine's only route to 128 KB of backgrounds and sprites.
So the textures come out of A and B, and every bank they take is one the main engine has to make
up for from the small banks, E, F and G.

Now count what the main engine wants from those five banks once 3D is on. There are the textures,
the texture palettes (the 3D engine can't use a texture without one), its backgrounds, its
sprites, extended palettes for backgrounds and extended palettes for sprites. That's six jobs for
five banks, and a bank does one job at a time. Something has to give.

Here are the banks again, set up for 3D:

<div data-widget="vram-banks" data-recipe="3D">This demonstration needs JavaScript.</div>

Bank A now holds textures and bank B the main engine's backgrounds. The sprites have moved to E, which is
64 KB, so the main engine has half the sprite memory it had. G holds texture palettes, and nothing is
left for extended background palettes, so the top screen can't have Image layers. The sub engine
doesn't notice any of this.

Now pick **3DBigTextures** from the Recipe menu, which gives textures two banks. Two banks let the 3D
engine use its most compact texture format (it needs one bank for the pictures and one for an index into
them), but the main engine is down to 64 KB of backgrounds and 16 KB of sprites. **3DAllVram** gives all
four big banks to textures and leaves the main engine 16 KB of each. It also takes C and D from
the sub engine, which falls back to its small banks, H and I.

Every 3D setup gives 2D something up. Which trade is right depends on the game. A racing game
wants texture memory and barely draws any 2D on its 3D screen; a mostly-2D game with one rotating
3D object wants as little 3D as possible.

## Recipes

A setting of all nine banks is what duality calls a {term}`VRAM recipe`. The four in the widget's menu
are built in, and **2D** is the one a game gets if it doesn't ask. This is what each one leaves you, with
the 3D on the main engine's screen:

| Recipe | Textures | Main engine: backgrounds, sprites | Sub engine: backgrounds, sprites | Image layers on |
|---|---|---|---|---|
| `2D` | none | 128 KB, 128 KB | 128 KB, 128 KB | both screens |
| `3D` | 128 KB | 128 KB, 64 KB | 128 KB, 128 KB | the sub engine's screen |
| `3DBigTextures` | 256 KB | 64 KB, 16 KB | 128 KB, 128 KB | the sub engine's screen |
| `3DAllVram` | 512 KB | 16 KB, 16 KB | 32 KB, 16 KB | neither |

Four more recipes are for special 3D techniques, and each of them gives a bank or two to pictures the
hardware captures while it draws. `3DDual` puts 3D on both screens, `3DViewport` draws a 3D scene into a
texture, `3DEcho` keeps a trail of earlier frames, and `3DMultipass` draws one 3D picture in two halves.

You choose one in the editor's **Project settings** under **VRAM recipe**, which writes it into
`project.json`:

```{code-block} json
:caption: project.json

"vramRecipe": "3D"
```

A scene file can have its own `"vramRecipe"` too, and it applies while that scene is loaded. The
recipe covers the whole console, but scenes are per screen, so the main engine's scene is the one
that decides. A game can also switch for a while from code with
`app::stage().setVramRecipe(&recipe, transition)`, and the switch happens under the transition,
because everything in VRAM has to be laid out and copied in again.

If none of them fits, you can write your own, one entry per bank, which is exactly what the
widget shows under "The setting" when you change a bank by hand:

```{code-block} json
:caption: project.json

"vramRecipe": {
  "A": "Textures 0", "B": "MainBg", "C": "SubBg", "D": "SubSprites",
  "E": "MainSprites", "F": "MainSpriteExtPalettes", "G": "TexturePalettes",
  "H": "SubBgExtPalettes", "I": "SubSpriteExtPalettes"
}
```

duality checks a recipe of your own against the same rules the widget follows, and refuses it with
the reason.

## When it doesn't fit

A recipe decides how much memory each screen has, so it also decides what a scene may put on
them. duality checks this when it builds your game, before anything runs. Ask for an Image layer on
the top screen with the 3D recipe, and the build stops with:

```text
scenes/vram_3d.scene.json: error: (file): the screen plan with the "3D" VRAM recipe, top screen: the VRAM recipe gives this screen no extended background palettes: no Image layers (use a Bitmap layer, or another recipe)
```

The {term}`screen plan` there is the list of what each of a screen's four background layers is
for, which chapter 4 covers. Some things can only be checked while the game runs, like a recipe
switched from code, or more sprite images in the tree at once than the sprite memory holds. Then
the game stops with a message saying what didn't fit and how much was in use, such as "sprite
VRAM full (top screen): can't fit 1 frame of 64x64 (64 of 64 KB in use)". It never draws garbage
and carries on.

## Try it

Open `examples/course/03-vram` and run it. The top screen has a scene for each of the four
recipes in the table, and Left and Right step through them. With 2D you get sprites and text; with the three 3D recipes a box
turns on the 3D layer, and with 3DAllVram the top screen has no text at all, because 16 KB of
background memory is too little for labels. The bottom screen reports what the recipe in force gave
each engine and the 3D engine, read from the engine itself.

Look at how the bottom screen is written. It uses the debug text, not Labels, because Labels need
48 KB of background memory and with 3DAllVram the bottom screen only has 32. Then open
`scenes/vram_3d.scene.json`, set `"BG2"` in its screen plan to `"Image Sky"` and build, and you'll
get the error above.

Every number in this chapter, with where it comes from, is on [Numbers and sources](numbers.md).

Next, the tiles and maps that fill all that background memory, and the four layers they make.
