# The machine at a glance

*Example project: `examples/course/01-machine`. [Try it](#try-it), at the end, says what to do with it.*

A DS game puts a new picture on the screen 60 times a second. For each one it reads the buttons, moves
everything that moves and works out what to draw, on a processor that ticks 67 million times a second. A
laptop's ticks a few billion times. The whole machine has 4 MB of memory, about the size of one photo from a
phone, and it has no hardware for numbers like 0.5.

Thousands of games fit inside those limits, and yours will too, but it's much easier when you
know where the walls are before you walk into them.

So let's look inside. Here's everything a game has to deal with, roughly where it sits:

<div data-widget="ds-schematic">This demonstration needs JavaScript.</div>

We'll go through it piece by piece, starting with the fact that there are two processors, and only one of
them is yours.

## Two processors

Your game runs on the {term}`ARM9`, at 67 MHz. Next to it sits a smaller, slower one, the
{term}`ARM7`, at 33 MHz, and it does the chores. It plays the sound, reads the touch screen, the X
and Y buttons and the lid, listens to the microphone and talks to Wi-Fi. That hardware is wired
only to the ARM7, so when your game plays a sound, the ARM9 doesn't play it. It drops a short
message into a queue between the two, the {term}`IPC FIFO`, and the ARM7 picks it up.

You'll never write code for the ARM7. duality runs a ready-made program there (from BlocksDS, the
toolkit duality is built on), and the engine's sound and input functions send it messages for you.
From here on, "the processor" means the ARM9.

A word on units before we go on. 67 MHz means the ARM9's {term}`clock` ticks 67 million times a
second. Each tick is a {term}`cycle`, and a simple instruction, like adding two numbers, takes one.
Everything your game does costs cycles, and you get a fixed amount of them for every picture you
put on the screen. How many? For that we need to look at how
the screen is drawn.

## Sixty pictures a second

The screen isn't drawn all at once. The hardware paints it one line at a time, from the top down,
and there are 192 of these {term}`scanlines <scanline>`. Then it pauses for a while, as long as it would take to
draw another 71 lines, before starting again at the top. That pause is the {term}`V-blank`. It's
the moment to change what's on screen, because nothing is being drawn and a change can't show up
halfway down the picture.

192 lines plus 71 of pause makes 263, and the whole thing repeats 59.83 times a second. One round
is a {term}`frame`. Divide the ARM9's clock by the frame rate and you get the number this course
keeps coming back to:

**1,120,380 cycles per frame.**

That's your budget. Reading the buttons, running every node's `process()`, physics, animation and
getting the next picture ready all have to fit in there, 60 times a second. (`process()` is the function of a
[script](../getting-started/key-concepts.md#scripts) that duality calls on every frame.)

duality starts a frame's work the moment the V-blank begins, and hands the finished picture to the
hardware at the next V-blank. So what happens when the work isn't done in time? Drag the work past
the end of the frame and watch:

<div data-widget="frame-time">This demonstration needs JavaScript.</div>

The new picture isn't ready, so the screen simply shows the old one again. Nothing tears and
nothing crashes; the game runs at half speed, or a third. It slows down instead of skipping ahead.

That's also why speeds in duality are in pixels per frame. PC games measure how long each frame took and
move things by that much, often through a number called `delta`, because on a PC no two frames take the
same time. On the DS every frame is the same length, so there's nothing to measure and duality has no
`delta`. A game that doesn't fit its frame shows up as slow motion right away, and the fix is to do less work.

## Where the cycles go

A million cycles sounds like plenty, and for a lot of game logic it is. The catch is that a cycle
only buys you an instruction when the data it needs is close at hand, and on the DS, most memory
isn't.

The big memory, where your code, your nodes and all your game's data live, is the
{term}`main RAM`, and there are 4 MB of it. It sits outside the processor, and fetching from it is slow. So the
ARM9 keeps two small, fast memories right next to itself:

- the {term}`caches <cache>`, 8 KB for code and 4 KB for data, which hold copies of whatever was
  read from main RAM recently;
- the {term}`TCM`, 32 KB for code and 16 KB for data, which isn't a copy of anything. It's just
  memory that's always fast.

Reading from either takes one cycle. Reading from main RAM when the value isn't in the cache, a
*cache miss*, takes 46. And when that happens, the cache doesn't fetch just the one value. It
fetches the whole 32 bytes around it, a cache line, so the next seven values are already there and
cost one cycle each.

Which means it matters a lot *how* you read memory. Go through an array in order and you pay for a
miss once every eight values. Jump around, say by following pointers from one object to another,
and nearly every read is a miss. Here is the same work done three ways, reading each of the 4096 numbers
in a 16 KB block once:

| Where the numbers are | Cycles | Share of a frame |
|---|---|---|
| Fast memory (TCM) | 4,096 | 0.4% |
| Main RAM, read in order | 27,136 | 2.4% |
| Main RAM, jumping around | 188,416 | 17% |

(These are counted from the published timings rather than measured, and they leave out the loop's
own instructions. The real cache is a little cleverer about what it keeps, but not by much.)

GBATEK, the reference that DS programmers and emulator authors work from, says that when the
67 MHz ARM9 runs from main RAM and keeps missing the cache, it manages "barely about 8..16 MHz".
duality takes that seriously in the few places that run hundreds of times a frame. The code that
runs once for every line of the screen, for example, lives in the fast code memory, where it
never waits. Your game code runs from main RAM through the cache, and for game logic that's fine. Remember,
though, that a loop over a thousand scattered objects is a very different thing from a loop over a thousand
numbers in a row.

There's also only 4 MB of main RAM, and nothing to fall back on when it runs out. So
duality never asks for memory one object at a time while the game is running. When a scene loads,
its nodes are laid out one after another in a fixed block, the scene memory, and when the scene
ends, the whole block is wiped in one go. Nothing gets freed piece by piece, so memory can't
fragment, and how much a scene uses is an exact number. If a block fills up, the game stops with a
message saying which one, instead of failing somewhere strange ten minutes later.

## No floats

A speed of one and a half pixels per frame sounds harmless, but the DS has trouble with the half. Neither processor has a {term}`floating-point unit <FPU>`,
the hardware that does arithmetic on `float` and `double`. You *can* still write `float` in C++,
and the compiler turns each operation into a call to library code that does it with many integer
instructions. A few of them a frame do no harm, but they add up fast, as the table below shows.

DS games use {term}`fixed point` instead. A number with a fraction is stored as a whole number,
scaled up. duality's {doc}`fx12 <../reference/fx12>` scales by 4096, so 1.0 is stored
as 4096, 0.5 as 2048, and the smallest step is 1/4096, about 0.00024. Adding two fx12 numbers is
an ordinary integer addition. Multiplying is an integer multiplication and a shift.

Here is what each costs in ARM9 cycles, measured on a DSi running at the DS's 67 MHz:

| Operation | `fx12` | `float` |
|---|---|---|
| Add | 2 | 56 |
| Compare (`<`) | 4.5 | 54 |
| Multiply | 23 | 37 |
| Divide | 122 | 132 |
| Move a point through a 3x4 matrix (9 multiplications, 9 additions) | 279 | 875 |

Moving a thousand points, as a 3D game might, takes 25% of a frame with fx12 and 78% with `float`. Most of the
difference comes from adding and comparing, which the ARM9 does on whole numbers in an instruction or two.
Multiplying gains less, because ordinary game code is compiled to Thumb, a compact form of the ARM9's
instructions that has no 64-bit multiplication, so every fx12 multiplication calls a small function. In the
engine's fast code memory, which uses the full instructions, it takes 7 cycles, and the thousand points take 8%
of a frame.

(These are best cases, with everything already in the cache or in fast memory, and can be off by a cycle
or two.)

The price is that most decimals can't be stored exactly. 0.1 times 4096 is 409.6, so it's stored as 410,
which stands for 0.100098, a tiny bit too big. For a position that's invisible. Add it up a thousand times
and you get 100.1 instead of 100. In practice you rarely notice. In exchange, the same inputs
always give exactly the same results, on the DS and on your PC, which floats can't promise.

All of duality's maths uses fx12, including positions, speeds, scales and angles. When you write a decimal in your
code, `fx12 speed = 1.5;`, it's converted while compiling, so it costs nothing at run time. A
`double` calculated while the game runs won't compile at all, so a slow float can't sneak in by
accident.

Division needs one more trick, because the ARM9 has no divide instruction either. The DS adds a small
hardware divider next to it (36 cycles for a 32-bit division, 68 for the 64-bit one that fx12 needs) and a
square-root unit (26 cycles), and duality's maths uses both. Handing over the numbers and fetching the answer
costs time too, so in the table a division takes about five times as long as a multiplication. Dividing by a
whole power of two written in the code, as in `x / 4`, is cheap, because the compiler turns it into a shift.

## DS or DSi

The DSi, the later model, has more of everything that matters here. When a program runs in
{term}`DSi mode`, the ARM9 runs at 134 MHz, twice as fast, so the budget doubles to 2,240,760
cycles a frame, and there's 16 MB of main RAM instead of 4. Everything else in this course (the
screens, the video memory, the sprites, 3D, sound) is the same on both. A 3DS runs DS and DSi
games the way a DSi does.

By default, duality builds a game for the DS, and it runs on all three. On a DSi it runs in DSi
mode, and duality turns the clock up to 134 MHz there. But a game built for the DS still has to
fit a DS's frame and its 4 MB (the build refuses a program over 3.5 MB). The DSi's speed is
headroom, not something to count on.

If your game genuinely needs more, set **Console** to **DSi** in the editor's Project settings
(`"console": "DSi"` in `project.json`). The game then gets up to 15.5 MB and always runs at 134
MHz, but it only starts on a DSi or a 3DS. On an original DS it stops at once with "This game needs
a Nintendo DSi (or a 3DS)." You'd be giving up everyone who owns an original DS, and most games
don't need to.

Whichever you choose, time your game on the console it's meant for. The PC host (the window Play opens on
your PC) runs the same game many times faster, so it can't tell you whether a frame fits; melonDS in DS mode, or a
real DS, can. When frames repeat on the DS, duality writes a line to the log once a second saying
which parts of the frame took the time.

## Try it

Open `examples/course/01-machine` in the editor and run it in melonDS. It shows how many of the
1,120,380 cycles the last frame used, and a ball that moves 2 pixels every frame. Press Up to add
work, ten thousand fx12 multiplications at a time, and watch the cycles climb. When they pass the
budget, frames start repeating and the ball slows down, exactly as in the timeline above. Count
how many presses fit, then switch melonDS to DSi mode and count again.

Every number in this chapter, with where it comes from, is on [Numbers and sources](numbers.md).

Next, the two screens, and the two engines that draw them.
