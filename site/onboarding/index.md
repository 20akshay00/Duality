# The DS for game developers

You can make a small game in duality without knowing much about the DS. Sooner or later, though, a sprite
goes missing, a picture won't load or the game slows down, and the reason is in the machine: a handheld
from 2004 with two screens, 4 MB of memory and a 67 MHz processor.

None of it is hard once you've seen it. Each chapter takes one part of the DS, shows you how it
works with things you can poke at right on the page, and ends with a small project to run on the
real thing (or in an emulator). You don't need to know anything about graphics hardware to start. If words
like node and scene are new to you, read the [key concepts](../getting-started/key-concepts.md) first.

1. [The machine at a glance](machine.md): the two processors, memory, and how much time you get
   for a frame.
2. [Two screens, two 2D engines](screens.md): why each screen has its own drawing hardware, and
   what that means for your scenes.
3. [VRAM](vram.md): the 656 KB the display draws from, the nine banks it comes in, and what 3D
   costs 2D.
4. [Backgrounds and tile maps](backgrounds.md): why DS pictures are built from 8x8 tiles, the
   four layers each screen has, and why scrolling costs nothing.
5. [Sprites](sprites.md): the table of 128, the 32 rotation settings, the twelve shapes, and why
   too many sprites on one line go missing.
6. [Colour and palettes](colour.md): 32 levels where your art program has 256, pixels that are
   numbers into a palette, and why a tint on the DS uses up memory.
7. [Layering, transparency and windows](layers.md): four priorities for everything on a screen,
   one blend level per screen, windows, and a different setting on every line.
8. [3D](3d.md): one 3D engine whose picture is one more layer, 2048 polygons a frame, a picture
   drawn a line at a time, and textures in the recipe's slots.
9. [Sound](sound.md): 16 hardware channels shared by music and effects, chip sounds made from a few
   numbers, and why DS music is mostly not a recording.
10. [Time and memory](budget.md): where a frame's time goes and how to measure it on the DS, memory
    without a heap, and what the PC host can't tell you.
11. [Input and saves](input.md): 12 buttons, a touch screen that reports what the player
    calibrated, a keyboard drawn as one picture, and saves as files on an SD card.

If you meet a word you don't know, it's in the
[glossary](glossary.md); every number the course uses, and where it comes from, is on
[Numbers and sources](numbers.md).

```{toctree}
:hidden:
:numbered: 1

machine
screens
vram
backgrounds
sprites
colour
layers
3d
sound
budget
input
```
