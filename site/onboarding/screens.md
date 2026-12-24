# Two screens, two 2D engines

*Example project: `examples/course/02-screens`. [Try it](#try-it), at the end, says what to do with it.*

Put a spaceship on the DS's top screen, let it fly down past the hinge, and it should come out on the
bottom one. The first time you try it, the ship often disappears instead. Nothing is wrong with the ship.
Its picture was never given to the bottom screen.

The DS has two screens, each 256 by 192 pixels, one above the other, and only the bottom one
responds to touch. It's tempting to think of them as one tall window with a hinge in the middle,
but each screen has its own drawing hardware, with its own memory, and the two have nothing in
common on screen. That one fact explains most of what's odd about two-screen games.

## Two engines

A PC draws a game by painting one thing after another into a picture in memory, and then shows the finished
picture. The DS's 2D hardware has no such picture to paint into. A circuit called a {term}`2D engine` builds the picture as the screen is being lit, one {term}`scanline` at a
time, from a few ingredients it's been given:

- four {term}`background layers <background layer>`, BG0 to BG3, each a full-screen picture made of
  {term}`tiles <tile>` or a {term}`bitmap`;
- up to 128 {term}`sprites <sprite>`, small pictures it can put anywhere, listed in a table called
  {term}`OAM`;
- {term}`palettes <palette>`, the colours those pictures are painted in.

For each pixel of each line, the engine looks at all of these and picks what's in front, going by
each one's {term}`priority`. Chapters 4 to 7 take these ingredients one at a time. For now, the
point is where they live: in the engine's own corner of video memory ({term}`VRAM`), its own sprite
table and its own palettes.

And there are two of these engines, one for each screen. Their names are the plainest possible:
the **main** engine and the **sub** engine. (If you've met the Game Boy Advance, each one is that
machine's display hardware, copied twice and extended.)

Here they are, side by side, with the same ship on both screens:

<div data-widget="two-engines">This demonstration needs JavaScript.</div>

The sub engine can't borrow the ship from the main engine. Each engine reads only its own
memory, so to show the same picture on the other screen, its image has to be copied into the other
engine's memory as well. A picture on both screens is in memory twice, and a sprite on one screen
says nothing about the other.

So a world that covers both screens is really two pictures, each put together from its own engine's copy of
the art. duality does the copying for you. A {doc}`Sprite2D <../reference/sprite2d>` whose `screens` is Both gets its image uploaded
to each engine, and one on a single screen uploads it once. That setting is what the lost ship was missing.
The memory is spent twice, though, and in
chapter 3 you'll see how little of it there is.

## Not quite twins

The two engines draw the same kinds of layers and sprites the same way, but they aren't equal. The
main engine is the bigger one:

- it alone can show **3D**. The DS's 3D hardware hands its finished picture to the main engine, which
  shows it as background layer BG0. The sub engine never sees it.
- it alone can do {term}`display capture`: write its finished picture back into VRAM, to show it
  again later or on the other screen.
- it can be given far more memory: up to 512 KB for its backgrounds and 256 KB for its sprites,
  where the sub engine gets at most 128 KB of each. Only the main engine can show one big bitmap of
  512 by 1024 pixels.

So when a game has one screen that matters more, with the 3D, the big scrolling level or the most
sprites, that screen belongs to the main engine. Which raises the obvious question: which screen is
that?

## One bit

It can be either, because which engine drives which screen is decided by a single bit in one of
the console's registers (bit 15 of POWCNT1, if you want to look it up). Flip it and the main engine's picture
appears on the bottom screen and the sub engine's on the top, from the next frame on.

Nothing in memory moves when you do: each engine keeps its layers, its sprites and its memory
exactly as they were, and only the two wires in the drawing above cross over. The 3D goes with the main
engine, because it's part of the main engine's picture. Swapping is free,
and it's the simple way to get 3D onto the touch screen. (The other is display capture, which
chapter 8 comes back to; it costs VRAM and half the frame rate.)

duality starts with the main engine on the top screen, the usual choice: the top screen is where
most games put the action, and the touch screen gets the map, the inventory or the buttons. Since a
screen and an engine aren't the same thing, the engine has a word for each. `Engine` (`Main`,
`Sub`) is the hardware: sprites, VRAM, palettes and effects belong to an engine. `Screen` (`Top`,
`Bottom`) is what the player sees, and only the code that places scenes uses it.

## A scene per screen

How do [scenes](../getting-started/key-concepts.md#scenes) fit onto two screens? Each scene says how much of
the DS it takes, in its `"layout"`.

A **Dual** scene, the default, takes both screens and makes them one world. The top screen shows
world y 0 to 192 and the bottom one 256 to 448; the 64 pixels between stand for the gap at the
hinge, so a ball that falls off the top screen takes a moment before it appears on the bottom one.
Where a sprite is drawn follows from its position, but its image has to be in the memory of the
engine that draws it, and that's the `screens` property from earlier: Top by default, so a sprite
that travels from one screen to the other needs Both.

A **Single** scene takes one screen and is a world of its own, from (0, 0) at its top left. Two
Single scenes, one per screen, run side by side as separate games: each has its own nodes, physics,
cameras and memory, and one can change while the other carries on. That's how DS games usually
work: the levels change on the top screen while the map below stays put. In the editor, set it with
the **Scene** button on the canvas toolbar; the scene that starts on the other screen is **Other screen**
in Project settings (`"startSceneOther"` in `project.json`).

A Single scene keeps its engine for as long as it's loaded, so moving scenes between screens is the
bit flip from above:

```{code-block} cpp
:caption: in any script

app::stage().swapScreens(Transition::fade(12));   // the two scenes trade screens
app::stage().moveScene(Screen::Bottom, Screen::Top); // the bottom one moves up; the top one goes
```

Neither call reloads anything: the scenes keep running through the swap, with their state, their
timers and their positions. Only the stylus changes hands, since it always belongs to the scene on the bottom
screen. (A swapped Dual scene simply shows its world upside down: its top half below.)

## Try it

Open `examples/course/02-screens` in the editor and run it in melonDS. The top screen is the stage,
a box turning in 3D; the bottom one is a panel with a button. Each says which engine draws it and
for how long it's been running. Tap **Swap screens** (or press A): the stage, and its 3D, move to
the bottom screen, the panel moves up, and both clocks keep counting, because neither scene was
loaded again. Swap back with A, since the button is now out of the stylus's reach.

Every number in this chapter, with where it comes from, is on Numbers and sources, under
[The display and the frame](numbers.md#the-display-and-the-frame) and
[Video memory](numbers.md#video-memory).

Each engine has its own corner of video memory, and we've talked about it as if the corners were
fixed. In fact there's 656 KB of VRAM in nine pieces, and the game decides which engine gets which,
as the next chapter shows.
