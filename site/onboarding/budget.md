# Time and memory

*Example project: `examples/course/10-budget`. [Try it](#try-it), at the end, says what to do with it.*

The game stutters whenever the tenth enemy walks in. Or it stops halfway through a level, on the thirteenth
bullet. Until that moment nothing on the screen looked wrong.

Chapter 1 showed the two walls every DS game lives between. A frame has 1,120,380 cycles of the ARM9's time,
and work that doesn't fit makes the screen show the old picture again. The memory is 4 MB with nothing
behind it, so duality lays a scene's nodes out in one block and wipes it whole. Since then, every chapter has
added its own budget, sprites and tiles and channels, and each came with a counter. Time and memory are the
two left, and a game runs out of them without any picture going wrong first, so you have to go and look.

## Where the frame goes

duality's frame runs in a fixed order of stages: reading the input, the GUI, every node's
`process()`, tweens, working out where everything is on screen, physics, removing what was
`queueFree()`d, sound, drawing, and finally changing scene if one was asked for. On the DS, when
frames start repeating, the engine writes a line to the log once a second, such as "frames
dropped: 12 in the last second; slowest frame 19.4 ms: process 14.1, physics 2.3". That line
names the stage to look at.

Most of the time it's `process()`, because that's where your code is, and the cost there grows
with the number of nodes. A few things cost far more than they look. Remember the cache misses
from chapter 1, where following pointers between scattered objects made almost every read a 46-cycle
wait. A division is another one: the ARM9 has no divide instruction, so an fx12 division goes
through the hardware divider and takes dozens of cycles where a multiplication takes a few.
Anything a node does every frame is paid once per node, 60 times a second.

So when the log names `process`, the question is which node, and for that you measure.

## Measuring

`platform::ticks()` reads a free-running clock, so the time some code takes is the
difference between two readings:

```{code-block} cpp
:caption: source/enemies.h, inside process()

uint32_t t0 = platform::ticks();
updateEnemies();
uint32_t micros = platform::ticksToMicros(platform::ticks() - t0);
```

On the DS a tick is one cycle of the 33.5 MHz {term}`bus clock`, two of the ARM9's, so it's precise
enough for a single loop. `app::frameTimes()` gives the same kind of reading for each stage of the
last frame, which is what the log line is made from.

There's a catch, and it's the reason this section exists. The PC host runs the same game, with the
same code, thousands of times faster, and none of its timing says anything about the DS. A loop that
takes a few microseconds on your PC can take a quarter of the DS's frame. The cache,
the slow main RAM and the divider are all things your PC doesn't have, so the PC can't even tell you
which of two versions is faster on the DS. Measure in melonDS in DS mode, or on a real DS, and keep
the PC for finding bugs.

## Memory without a heap

A PC game can make and destroy objects without a thought. It asks the {term}`heap` for memory each
time it makes an object and gives it back when the object goes, and if memory ever runs short, the
operating system borrows some from the disk. On a DS, a heap has
two problems. It fails at a moment nobody can predict, and it can fail with plenty of memory
free, because of {term}`fragmentation`: objects come and go in any order, the free memory ends up
in gaps between the ones still alive, and a large object needs one gap that's long enough.

Here's one game's memory both ways. The same objects spawn and die in the same order on both
strips. Press "Play for a while" a few times and watch the top strip break up, then bring in the
boss:

<div data-widget="heap-vs-pool">This demonstration needs JavaScript.</div>

The heap refuses the boss with more than enough memory free in total, and whether it does depends
on everything that happened before, so the same game crashes for one player and not for another.
The bottom strip never changes shape. Everything in it was given its place when the scene loaded,
and that's how duality does it.

A scene's nodes come from a {term}`bump allocator`, which hands out memory by moving a marker
forward through one block and never gives any back until the whole block is reset. It's the
fastest allocator there is, a few instructions, and it can't fragment because nothing in the
middle is ever freed. That block is the scene memory, and it's the chapter's number:

**64 KB of scene memory, shared by both screens.**

The top screen's scene fills it from one end and the bottom screen's from the other, so either can
use what the other doesn't. A Sprite2D takes about 100 bytes, so 64 KB holds roughly 650 of them.
When a scene changes, its end of the block is reset in one go.

Things that come and go while the game runs, bullets and coins and enemies, come from a
{term}`pool` instead. A `ScenePool` takes slots, each the size of one instance of a scene, out of
scene memory. Left to itself it takes more whenever they're all in use, and given a number, as in
this chapter's game, it takes that many when its owner's `ready()` runs and stops there. Spawning fills a free slot and
`queueFree()` empties it at the end of the frame. Every slot is the same size, so a freed slot
always fits the next instance, and you can see in the widget that the pools' gaps are never the
problem. What a pool can have is a size. The 13th bullet in a pool of 12 stops the game with
"ScenePool 'bullet' is full: 12 of 12 instances in use (raise its capacity, or queueFree instances
sooner)", and it stops at the same spawn every time you play it the same way.

That's the trade duality makes everywhere: a limit you choose and can read, in exchange for no
failures you can't reproduce. A scene that doesn't fit is caught as it loads, before any of it is
built, with "scene 'level2': needs 70312 bytes of scene (main engine) memory, only 65536 of
65536 free". The
signal connections and tweens have pools of their own, 256 connections and 32 tweens by default.

## The resource monitor

You've pressed F4 in the PC host in earlier chapters to count sprites left out or drawn untinted. It
opens the resource monitor, and its Overview lists first whatever needs attention: anything that
failed, anything full, anything that has been past three quarters at its highest since the scene
started. The highest matters as much as the current value, because a burst of explosions for two
frames needs the room as much as a steady load does.

For this chapter, the Memory tab is the one to read. It shows scene memory against its 64 KB, each
pool with its live instances against its size and the bytes it reserved, and the nodes of the
scene by type, largest share first. The per-frame scratch memory, the connections and the tweens
are on the Overview.

The counts are exact, because the monitor reads the engine's own books. Two things aren't the
DS's, though. Node sizes are the PC's, and a pointer is 8 bytes on the PC and 4 on the DS, so
every node is larger and scene memory fills sooner on the PC. The PC's warning is early rather than
wrong, and the DS's own check at load time is the one that decides. The Time tab shows the PC's
microseconds for each stage, which, as you've seen, tell you nothing about the DS.

## When the PC and the DS disagree

Speed and node sizes aren't the only differences. A few things work on the PC and quietly go wrong
on the DS, and the PC host can't warn you about them because it doesn't have the hardware that
causes them.

The first is a number read from an address that isn't a multiple of its size. A 32-bit value is
meant to start on a multiple of 4, and C++ keeps your variables that way. But if you read your own
binary file, a level format say, and point an `int32_t*` into the middle of it, the value can
start anywhere. The PC reads it correctly. The ARM9 reads the four bytes at the address rounded
down to a multiple of 4, and turns them so the byte you pointed at comes first. Say an
enemy's x is 100 and starts one byte late, after a byte holding 3. The PC reads 100. The DS reads
50,331,748, with no error and no crash, and the enemy simply isn't there. Copying the bytes into a variable with `memcpy` gives the right value on
both, and that's how duality reads its own scene files.

The second is {term}`DMA`, the copying unit from chapter 7. It reads main RAM directly and doesn't
see the ARM9's {term}`cache`, so data the processor has just written may still be in the cache and
not yet in RAM, and DMA copies the stale bytes. Code that hands DMA something it wrote must flush the cache
first, and DMA can't read the fast data memory where the stack lives at all. duality's own copies
do this, so it matters only if you write DMA code yourself, and then melonDS won't show it either,
because it doesn't emulate the cache. Only a real DS does.

## What you can change

- Scene memory: Project Settings > Engine limits, or `"limits": { "sceneMemory": 131072 }` in
  project.json, for 128 KB. It comes out of the 4 MB of main RAM, and a scene that needs more
  than 64 KB is often holding something that belongs in a pool.
- A pool's size: the number given to `ScenePool`'s `init` in `ready()`, usually from a property so it
  can be changed in the editor. Without a number the pool grows as it needs to.
- Every other fixed size the same way: the connection and tween pools, the Labels in a tree, a
  Label's length and the rest. The page lists them under Advanced, with what each one costs, and
  the DS's own limits beside them. When a game stops at a limit, its message names the setting.
- {doc}`SceneTree <../reference/scenetree>`'s `sceneMemory().used()` reads the scene's bytes in
  use from game code; `platform::ticks()` and `app::frameTimes()` read time.

## Try it

Open `examples/course/10-budget` and run it in melonDS. Press A to drop a ball; each one falls for
about a second and frees its slot at the bottom. The screen shows the balls in use against the
pool's 24, the scene memory and the pool's share of it, and, measured once a second with
`platform::ticks()`, the cycles for 1000 fx12 multiplications against 1000 divisions. Now hold B
to pour a ball every frame. More than 24 are soon falling at once and the game stops with the
pool's message.

Run it again and press X for heavy balls, which make every ball do 400 divisions a frame. Drop them
one at a time and watch `process()`'s share of the frame grow with each ball until frames start
repeating. Then run the same thing on the PC host (`run pc`), where the cycles stay near zero, and
compare its scene memory with the DS's.

Every number in this chapter, with where it comes from, is on [Numbers and sources](numbers.md).

Next, input and saves: the buttons, the touch screen and the lid, and keeping a player's progress.
