# Glossary

The hardware terms the course uses, each defined where it first appears in a chapter and collected
here. Numbers are on [Numbers and sources](numbers.md). Terms that are duality's own, not the
hardware's, say so.

```{glossary}
2D engine
  One of the DS's two circuits that build a screen's picture from background layers and sprites.
  The main engine is the more capable one (more VRAM, the 3D output, display capture); the sub engine
  draws the other screen. Either can be on either screen.

affine
  A layer or sprite drawn through a 2x2 matrix, so it can be rotated, scaled and sheared. From the
  mathematical term for a linear map plus a shift.

alpha blending
  Mixing a see-through pixel with the one under it: a number of sixteenths of each. On the DS the
  level is one setting per screen, and only two pixels are ever mixed.

ARM7
  The DS's second processor, at 33 MHz. It alone reaches the sound hardware, the touch screen, the X
  and Y buttons, the lid, the microphone, Wi-Fi and the clock. duality runs a ready-made program on it
  and never runs game code there.

ARM9
  The DS's main processor, at 67 MHz (134 MHz on a DSi in DSi mode). The game runs on it.

back face
  A polygon seen from behind, which is turning away from the camera. The geometry engine throws
  back faces out before storing them (back-face culling), so a closed shape keeps about half its
  polygons.

backdrop
  The colour a screen shows where no layer or sprite draws a pixel: entry 0 of the background
  palette.

background layer
  One of a 2D engine's four full-screen pictures, BG0 to BG3, built from tiles or a bitmap. Also
  called a background or BG.

banding
  Visible stripes where a smooth gradient has too few colours to change smoothly, as when 8-bit
  channels are rounded to the DS's 5 bits.

bank
  One of the nine pieces of VRAM, A to I. Each is given one use at a time, and each allows only some
  uses.

bitmap
  A picture stored as one value per pixel (a palette index or a colour), instead of as tiles.

bitmap sprite
  A sprite whose image is colours (15 bits each, plus a bit for transparency) instead of palette
  numbers. It can be see-through at its own level; it takes 2 bytes a pixel.

bpp
  Bits per pixel. 4bpp: 16 colours a pixel can choose from; 8bpp: 256.

bump allocator
  Memory handed out by moving a marker forward through one block, never freed piece by piece; the
  whole block is emptied at once. duality's scene memory is one.

bus clock
  The 33.5 MHz clock that memory and the hardware run at. GBATEK counts most timings in it; one bus
  cycle is two ARM9 cycles.

cache
  A small fast memory in the ARM9 that keeps copies of recently used main RAM. Reading data that is in
  the cache costs one cycle; reading data that isn't costs dozens.

calibration
  The two touches a player makes in System Settings, kept in the console's firmware. libnds uses them
  to turn the touch screen's readings into pixels, so a careless calibration moves every touch.

clock
  The signal that steps a processor or a bus: 67 MHz means 67 million {term}`cycles <cycle>` a
  second.

cycle
  One step of a {term}`clock`. A simple ARM9 instruction takes one ARM9 cycle; the course gives
  times in ARM9 cycles unless it says otherwise.

depth buffer
  The distance of what's drawn at each pixel, kept while a 3D picture is drawn, so that a new pixel
  is drawn only where it's nearer.

dither
  Mixing pixels of two colours in a pattern so that, from a distance, they look like a colour in
  between. duality's art import doesn't do it; an art program can.

DLDI
  Dynamically Linked Device Interface: a small driver that each flashcart supplies and that is patched
  into a homebrew program when it starts, so the program can read and write the flashcart's SD card.

DMA
  Direct memory access: a hardware unit that copies memory without the processor, either at once or
  timed to the display (each H-blank, each V-blank). Short for direct memory access.

display capture
  The main engine writing its finished picture into a VRAM bank, to be shown again later or on the
  other screen.

DSi mode
  A DSi running a program as a DSi program: four times the RAM and twice the ARM9's speed. A program
  built for both (duality's default) runs in DSi mode on a DSi and in DS mode on a DS; a program
  built for the DS alone runs in DS mode everywhere.

display mode
  A 2D engine's setting, 0 to 6, that decides which kind each of its four background layers is
  (text, affine, extended). duality uses mode 5 on both engines.

double size
  An affine sprite drawn in a box twice as wide and tall as its image, so its corners aren't cut off
  when it turns. duality turns it on for every turned or scaled sprite. The engine spends drawing
  time on the whole box, so the sprite costs more of each line's time.

DTCM
  Data tightly coupled memory: 16 KB of ARM9 memory that is always as fast as the cache. duality keeps
  the stack there. See {term}`TCM`.

duty cycle
  How much of each wave a square-wave channel spends high, 1 to 7 eighths. It changes the tone from
  thin to round.

edge marking
  The rendering engine's outline pass: a one-pixel line in one of 8 colours where a 3D shape meets
  something further away with another polygon ID.

extended palette
  An extra set of 16 palettes of 256 colours, held in a small VRAM bank. With them, 256-colour
  backgrounds and sprites can each choose a palette, as 16-colour ones can.

extended layer
  A background layer that can turn and scale, with a map of up to 1024 tiles that can be flipped
  and given palettes, or a bitmap instead of tiles. duality's image layers (Front and Back) are
  extended layers.

FAT
  The file system of SD cards (File Allocation Table). BlocksDS provides it, so a homebrew program
  saves with ordinary files.

fixed point
  Numbers with fractions stored as whole numbers: duality's `fx12` keeps 12 bits after the binary
  point, so it counts in steps of 1/4096. Used because the DS has no {term}`FPU`.

flashcart
  A cartridge with an SD card slot, for running homebrew on a DS. It is not a Nintendo product; each
  kind has its own {term}`DLDI` driver.

fog
  3D surfaces fading into one colour with distance, by a table of 32 steps. One fog per 3D picture.

fragmentation
  Free memory broken into gaps between things still in use, so that a large piece may not fit
  although enough memory is free in total.

FPU
  Floating-point unit: the hardware that does arithmetic on `float` and `double`. The DS has none, so
  floating point is done by slow library code.

frame
  One full picture: 263 lines, about 1/60 of a second. The game updates once per frame.

GBATEK
  Martin Korth's technical reference for the Game Boy Advance and the DS, the source of most numbers in
  this course.

geometry engine
  The first half of the DS's 3D hardware: it moves each vertex through its matrices onto the screen,
  lights it, throws out back faces and what's off the screen, and stores the polygons it keeps, at
  most 2048 polygons and 6144 vertices a frame.

H-blank
  Horizontal blank: the pause after each line is drawn, before the next. Registers changed here take
  effect on the next line.

heap
  The memory a program asks for one object at a time (`new`, `malloc`) and gives back in any order.
  duality doesn't use one during gameplay.

IMA-ADPCM
  A way to store sound in 4 bits a sample: each sample is the change from the one before, in steps
  that grow while the sound changes fast. A quarter of 16-bit {term}`PCM`'s size; the sound channels
  can play it.

IPC FIFO
  The queue through which the ARM9 and the ARM7 send each other short messages. IPC: interprocess
  communication; FIFO: first in, first out.

ITCM
  Instruction tightly coupled memory: 32 KB of ARM9 memory for code that must run fast. See
  {term}`TCM`.

line cache
  The rendering engine's store of 48 finished lines of the 3D picture, filled ahead of the screen and
  emptied by it one line at a time. If it runs empty, a line is late.

line effect
  duality's term: a node that changes a screen's display settings line by line (a layer's position,
  its opacity, the backdrop colour), copied into the registers in each H-blank. WaveEffect,
  PerspectiveEffect and GradientEffect are line effects.

main RAM
  The DS's general memory: 4 MB on a DS, 16 MB on a DSi. Code, the node tree and all game data live
  here. It is far slower than the cache.

map
  A background layer's table of which tile goes where, one entry per 8x8 cell.

master brightness
  A per-screen setting that fades the whole finished picture towards white or black.

mesh
  A 3D shape as a list of vertices joined into polygons, stored around its own origin.

mosaic
  Drawing a layer or a sprite in blocks of 1 to 16 pixels, each the colour of its top-left pixel.
  One block size per screen for layers and one for sprites.

OAM
  Object attribute memory: the table of 128 sprites per engine (position, size, image, palette,
  priority). Short for object attribute memory; "object" is the hardware's word for a sprite.

palette
  A list of colours that pixels refer to by number. Changing a palette entry recolours every pixel
  using it, without touching the pixels.

palette cycle
  An animation made by passing colours along a run of palette entries every few frames, so the
  picture seems to move (water, lights) without a pixel being redrawn. Set in an image's import
  settings.

palette slot
  duality's term: one of a screen's 16 palettes of a kind (16-colour sprites, 256-colour sprites,
  Image layers), held by an image while it's shown there, or by a tinted copy of its palette.

PCM
  Pulse-code modulation: sound stored as one number per sample. IMA-ADPCM is a compressed form at 4
  bits per sample.

polygon
  A triangle or a four-sided shape (quad) drawn by the 3D engine.

pool
  A fixed number of same-sized slots for objects that come and go; a freed slot always fits the
  next object. duality's `ScenePool` holds instances of a scene.

priority
  A number from 0 (front) to 3 (back) on each layer and sprite that decides what is drawn in front.

PSG
  Programmable sound generator: channels that make a square wave or noise by themselves, without a
  recorded sample.

register
  A small memory location that controls the hardware: writing a number to it changes what the
  hardware does (where a layer is, which mode is on). The 2D engines read theirs as they draw.

rendering engine
  The second half of the DS's 3D hardware: it draws the stored polygons a line at a time, with their
  textures, depth and see-through levels, and hands each line to the main engine as BG0.

sample
  One number in a recording, how far the speaker is pushed at one moment. A sound is many of them in
  a row.

sample rate
  How many samples a second a recording has, or a channel plays. The DS's output runs at 32,768;
  duality keeps effects at up to 22,050.

scanline
  One horizontal line of the screen. The hardware draws a screen one line at a time, 192 a frame.

screen plan
  duality's term: what each of a screen's four background layers is used for (text, an image, a
  bitmap, 3D, nothing).

sound channel
  One of the DS's 16 hardware voices. Each plays one sound at a time, with its own rate, volume and
  place between the speakers, and the hardware adds them together. Played by the {term}`ARM7` only.

sprite
  A small picture the hardware draws at any position, over or between the background layers. Up to
  128 per engine.

sprite window
  A window whose shape is the opaque pixels of every sprite marked as a window; those sprites aren't
  drawn themselves. One per screen, beside the two rectangular windows.

streaming
  Playing a recording from a file a little at a time, refilling a small buffer while a channel plays
  from it, so the whole recording never has to be in RAM. duality streams music from the ROM's files.

TCM
  Tightly coupled memory: small memories inside the ARM9 that are always fast, unlike main RAM. The
  ARM9 has two, {term}`ITCM` and {term}`DTCM`.

text layer
  A background layer that can scroll but not turn or scale; its map names up to 1024 tiles. Despite
  the name, it shows any tiles. duality uses BG0 and BG1 as text layers for debug text and Labels.

texel
  A pixel of a texture.

texture
  An image painted onto 3D polygons, held in VRAM banks given to textures.

texture slot
  One of four 128 KB places the 3D engine reads textures from; banks A to D can be mapped to them.
  A VRAM recipe gives 3D one, two or all four.

tile
  An 8x8 block of pixels. Backgrounds and sprites are built from tiles.

tile pool
  duality's term: the tiles a screen's two image layers share, at most 1024 (tile 0 stays blank, so
  1023 for pictures). Each distinct tile is stored once, whichever image uses it.

toon shading
  Lighting in flat bands instead of a smooth gradient: a surface's light level picks a colour from a
  32-entry table the whole 3D picture shares.

tracker module
  Music stored as short instrument samples plus the notes that play them (`.xm`, `.it`, `.s3m`,
  `.mod` files), so its size doesn't grow with its length. Made with trackers such as OpenMPT,
  MilkyTracker or Furnace.

V-blank
  Vertical blank: the 71 lines after the last visible line of a frame, when the screen isn't being
  drawn. The safe time to change what the hardware reads (sprites, palettes).

vertex
  A corner of a polygon. Neighbouring polygons can share vertices.

VRAM
  Video RAM: the 656 KB the display hardware reads pictures from. Short for video random-access
  memory.

VRAM recipe
  duality's term: which use each of the nine VRAM banks has. A game picks a built-in recipe or writes
  its own.

window
  A rectangle (or a sprite's shape) inside which a different set of layers is shown, or effects
  apply.
```
