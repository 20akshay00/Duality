# Numbers and sources

Every hardware number the course uses, with where it comes from. Most come from
[GBATEK](https://problemkaputt.de/gbatek.htm), Martin Korth's technical reference for the Game Boy
Advance and the DS: the document that emulators and homebrew tools are written against. Links below
go to the section that states the number. Sections whose names start with "LCD" are GBATEK's Game Boy
Advance chapters: the DS's 2D engines are two copies of the Game Boy Advance's, extended, so GBATEK
describes the shared parts there.

A number marked *not documented* is one GBATEK doesn't give; the course says so where it uses it, and
gives a value only once it has been measured on a DSi.

Sizes: 1 KB = 1024 bytes, 1 MB = 1024 KB.

## Processors and memory

| What | Value | Source |
|---|---|---|
| Bus clock (the clock most timings count in) | 33.513982 MHz | [DS Memory Timings](https://problemkaputt.de/gbatek.htm#dsmemorytimings) |
| ARM9 clock (runs the game) | 67.03 MHz, twice the bus clock | [DS Memory Timings](https://problemkaputt.de/gbatek.htm#dsmemorytimings) |
| ARM9 clock on a DSi in DSi mode | 134.06 MHz | [DSi Control Registers (SCFG)](https://problemkaputt.de/gbatek.htm#dsicontrolregistersscfg), SCFG_CLK |
| ARM7 clock (runs sound, touch, Wi-Fi) | 33.51 MHz, the bus clock | [DS Memory Timings](https://problemkaputt.de/gbatek.htm#dsmemorytimings) |
| Floating-point unit | none on either processor | ARM946E-S and ARM7TDMI technical reference manuals (GBATEK lists the cores, [DS Technical Data](https://problemkaputt.de/gbatek.htm#dstechnicaldata)) |
| Cost of `fx12` and `float` operations | add 2 and 56 ARM9 cycles, compare 4.5 and 54, multiply 23 and 37, divide 122 and 132, a point through a 3x4 matrix 279 and 875; from fast code memory, `fx12` multiplies in 7 and moves the point in 91 | measured on a DSi at 67 MHz, `hardware_probes/float_cost` README |
| Hardware divider | 32/32 bits: 18 bus cycles; 64/32 and 64/64: 34 | [DS Maths](https://problemkaputt.de/gbatek.htm#dsmaths), DIVCNT |
| Hardware square root | 13 bus cycles | [DS Maths](https://problemkaputt.de/gbatek.htm#dsmaths), SQRTCNT |
| Main RAM | 4 MB (DS), 16 MB (DSi) | [DS Technical Data](https://problemkaputt.de/gbatek.htm#dstechnicaldata); [DSi I/O Map](https://problemkaputt.de/gbatek.htm#dsiiomap) |
| Main RAM bus | 16 bits wide | [DS Memory Timings](https://problemkaputt.de/gbatek.htm#dsmemorytimings) |
| ITCM, DTCM (ARM9's fast memories) | 32 KB, 16 KB | [DS Memory Control - Cache and TCM](https://problemkaputt.de/gbatek.htm#dsmemorycontrolcacheandtcm) |
| ARM9 caches | instruction 8 KB, data 4 KB, lines of 32 bytes | [DS Memory Control - Cache and TCM](https://problemkaputt.de/gbatek.htm#dsmemorycontrolcacheandtcm) |
| ARM9 access to TCM or a cache hit | 1 ARM9 cycle | [DS Memory Timings](https://problemkaputt.de/gbatek.htm#dsmemorytimings) |
| ARM9 cache miss in main RAM (fills one 32-byte line) | 23 bus cycles (46 ARM9 cycles) | [DS Memory Timings](https://problemkaputt.de/gbatek.htm#dsmemorytimings) |
| ARM7's own RAM; RAM shared by both | 64 KB; 32 KB (split 32/0, 16/16 or 0/32) | [DS Memory Control - WRAM](https://problemkaputt.de/gbatek.htm#dsmemorycontrolwram) |
| DMA channels | 4 per processor | [DS DMA Transfers](https://problemkaputt.de/gbatek.htm#dsdmatransfers) |
| DMA and the cache | DMA can't read TCM; a copy from main RAM needs the data cache flushed first | [DS DMA Transfers](https://problemkaputt.de/gbatek.htm#dsdmatransfers) |
| A 32-bit read from an address that isn't a multiple of 4 | reads the word at the address rounded down, rotated right by 8 bits per byte of difference; no error | [ARM CPU Memory Alignments](https://problemkaputt.de/gbatek.htm#armcpumemoryalignments) |

## The display and the frame

| What | Value | Source |
|---|---|---|
| Screens | 2, each 256 x 192 pixels; only the bottom one is a touch screen | [DS Video Stuff](https://problemkaputt.de/gbatek.htm#dsvideostuff) |
| Which engine drives which screen | swappable by one bit (POWCNT1 bit 15) | [DS Power Control](https://problemkaputt.de/gbatek.htm#dspowercontrol) |
| Lines per frame | 263: 192 drawn, 71 of V-blank | [DS Video Stuff](https://problemkaputt.de/gbatek.htm#dsvideostuff) |
| Pixels per line | 355: 256 drawn, 99 of H-blank | [DS Video Stuff](https://problemkaputt.de/gbatek.htm#dsvideostuff) |
| Registers changed per line | a DMA channel can copy to the display registers in every H-blank of the 192 drawn lines (not during V-blank) | [DS DMA Transfers](https://problemkaputt.de/gbatek.htm#dsdmatransfers) |
| Frame rate | 59.8261 frames a second | [DS Video Stuff](https://problemkaputt.de/gbatek.htm#dsvideostuff) |
| ARM9 cycles per frame | 1,120,380 (DSi mode: 2,240,760) | computed: 6 bus cycles a pixel x 355 x 263, times 2 |
| Writes of single bytes to VRAM, palettes, OAM | ignored; write 16 or 32 bits | [DS Memory Control - VRAM](https://problemkaputt.de/gbatek.htm#dsmemorycontrolvram) |

## Video memory

| What | Value | Source |
|---|---|---|
| VRAM | 656 KB in nine banks: A, B, C, D 128 KB each; E 64 KB; F, G 16 KB each; H 32 KB; I 16 KB | [DS Memory Control - VRAM](https://problemkaputt.de/gbatek.htm#dsmemorycontrolvram) |
| Uses per bank | one at a time | as above |
| A, B | main backgrounds, main sprites, 3D textures, CPU | as above |
| C | main backgrounds, sub backgrounds, 3D textures, ARM7, CPU | as above |
| D | main backgrounds, sub sprites, 3D textures, ARM7, CPU | as above |
| E | main backgrounds, main sprites, texture palettes, main background extended palettes, CPU | as above |
| F, G | main backgrounds, main sprites, texture palettes, main background or sprite extended palettes, CPU | as above |
| H | sub backgrounds, sub background extended palettes, CPU | as above |
| I | sub backgrounds, sub sprites, sub sprite extended palettes, CPU | as above |
| Most each engine can be given | main: backgrounds 512 KB, sprites 256 KB; sub: backgrounds 128 KB, sprites 128 KB | as above |
| OAM (sprite table) | 1 KB per engine | [DS Video Stuff](https://problemkaputt.de/gbatek.htm#dsvideostuff) |
| Palette memory | 512 bytes for backgrounds and 512 for sprites, per engine | [LCD Color Palettes](https://problemkaputt.de/gbatek.htm#lcdcolorpalettes) |

## Backgrounds

| What | Value | Source |
|---|---|---|
| Background layers | 4 per engine, BG0-BG3 | [DS Video BG Modes / Control](https://problemkaputt.de/gbatek.htm#dsvideobgmodescontrol) |
| Kinds of layer | text (tiles, scrolling), affine (tiles, rotate and scale), extended (affine with 1024 tiles, or a bitmap); which layer may be which is set by the mode, 0-6 | as above |
| 3D | shown as the main engine's BG0 only | [DS 3D Final 2D Output](https://problemkaputt.de/gbatek.htm#ds3dfinal2doutput) |
| Tile | 8 x 8 pixels: 32 bytes at 16 colours, 64 bytes at 256 | [LCD VRAM Character Data](https://problemkaputt.de/gbatek.htm#lcdvramcharacterdata) |
| Tiles a map can name | text and extended: 1024; affine: 256 | [LCD VRAM BG Screen Data Format](https://problemkaputt.de/gbatek.htm#lcdvrambgscreendataformatbgmap) |
| Text map sizes | 256x256, 512x256, 256x512, 512x512 pixels | [LCD I/O BG Control](https://problemkaputt.de/gbatek.htm#lcdiobgcontrol) |
| Affine map sizes | 128 to 1024 pixels, square | as above |
| Bitmap sizes | 128x128, 256x256, 512x256, 512x512; one large bitmap of 512x1024 or 1024x512 (main, mode 6) | [DS Video BG Modes / Control](https://problemkaputt.de/gbatek.htm#dsvideobgmodescontrol) |
| Scrolling | one register pair per layer, set once a frame | [LCD I/O BG Scrolling](https://problemkaputt.de/gbatek.htm#lcdiobgscrolling) |
| Rotation and scale | per affine or extended layer: a 2x2 matrix, four 16-bit numbers with 8 bits of fraction (PA, PB, PC, PD), and a 28-bit reference point with 8 bits of fraction (X, Y) | [LCD I/O BG Rotation/Scaling](https://problemkaputt.de/gbatek.htm#lcdiobgrotationscaling) |
| Map entry | text and extended: 2 bytes (tile number 10 bits, flip left-right, flip upside down, palette 4 bits); affine: 1 byte (tile number only) | [LCD VRAM BG Screen Data Format](https://problemkaputt.de/gbatek.htm#lcdvrambgscreendataformatbgmap) |

## Sprites

| What | Value | Source |
|---|---|---|
| Sprites | 128 per engine | [LCD OBJ - Overview](https://problemkaputt.de/gbatek.htm#lcdobjoverview) |
| Rotation and scaling settings | 32 per engine, shared by any number of sprites | as above |
| Sizes | 12: 8x8, 16x16, 32x32, 64x64; 16x8, 32x8, 32x16, 64x32; 8x16, 8x32, 16x32, 32x64 | [LCD OBJ - OAM Attributes](https://problemkaputt.de/gbatek.htm#lcdobjoamattributes) |
| Sprite image memory | main up to 256 KB, sub up to 128 KB | [DS Video OBJs](https://problemkaputt.de/gbatek.htm#dsvideoobjs) |
| Bitmap sprites | 15-bit colour per pixel, with a transparency bit | as above |
| Sprites one line can draw | *not documented* for the DS; to be measured on a DSi. The Game Boy Advance's, which GBATEK gives: 1210 cycles a line, a sprite costing its width, or 10 + 2 x its double-size width when affine | [LCD OBJ - Overview](https://problemkaputt.de/gbatek.htm#lcdobjoverview) |

## Colour and compositing

| What | Value | Source |
|---|---|---|
| Colour | 15 bits: 32 levels each of red, green and blue (32,768 colours) | [LCD Color Palettes](https://problemkaputt.de/gbatek.htm#lcdcolorpalettes) |
| Palettes | 256 colours for backgrounds and 256 for sprites per engine, used whole or as 16 of 16 | as above |
| Extended palettes | backgrounds: 4 slots of 16 x 256 colours (32 KB); sprites: 16 x 256 colours (8 KB); per engine | [DS Video Extended Palettes](https://problemkaputt.de/gbatek.htm#dsvideoextendedpalettes) |
| Transparency | colour 0 of every palette | as above |
| Priorities | 0 (front) to 3, for layers and sprites | [LCD I/O BG Control](https://problemkaputt.de/gbatek.htm#lcdiobgcontrol) |
| Blending | one effect per engine: blend a first-target set over a second-target set, or fade the first towards white or black; 17 steps | [LCD I/O Color Special Effects](https://problemkaputt.de/gbatek.htm#lcdiocolorspecialeffects) |
| Sprites in blending | all sprites are one layer to the colour effect, so a see-through sprite blends with the layer under it, never with another sprite | [LCD I/O Color Special Effects](https://problemkaputt.de/gbatek.htm#lcdiocolorspecialeffects) |
| Master brightness | the whole screen towards white or black, 17 steps, per engine | [DS Video Stuff](https://problemkaputt.de/gbatek.htm#dsvideostuff) |
| Windows | 2 rectangles and a sprite-shaped window, each up to 255 pixels wide | [LCD I/O Window Feature](https://problemkaputt.de/gbatek.htm#lcdiowindowfeature) |
| Mosaic | blocks of 1 to 16 pixels | [LCD I/O Mosaic Function](https://problemkaputt.de/gbatek.htm#lcdiomosaicfunction) |

## 3D

| What | Value | Source |
|---|---|---|
| 3D engines | 1, on the main engine | [DS 3D Final 2D Output](https://problemkaputt.de/gbatek.htm#ds3dfinal2doutput) |
| Polygons and vertices per frame | 2048 and 6144 | [DS 3D Status](https://problemkaputt.de/gbatek.htm#ds3dstatus) |
| Work per line | limited; a frame with too much on some lines draws them wrong. No polygon count is documented; to be measured on a DSi | [DS 3D Overview](https://problemkaputt.de/gbatek.htm#ds3doverview) |
| Line cache | 48 lines; drawing starts at line 214, 49 line times before the screen's line 0; RDLINES_COUNT gives the fewest lines held in the last frame (0-46), DISP3DCNT bit 12 a late line | [DS 3D Status](https://problemkaputt.de/gbatek.htm#ds3dstatus), [DS 3D Display Control](https://problemkaputt.de/gbatek.htm#ds3ddisplaycontrol) |
| Line time | 2130 bus cycles (355 pixels of 6), about 63.5 microseconds | computed from [DS Video Stuff](https://problemkaputt.de/gbatek.htm#dsvideostuff) |
| Vertex range | within 8 units of the mesh's origin, in steps of 1/4096 (VTX_16) | [DS 3D Polygon Definitions by Vertices](https://problemkaputt.de/gbatek.htm#ds3dpolygondefinitionsbyvertices) |
| Texture memory | up to 512 KB (banks A-D); texture palettes up to 96 KB (E, F, G) | [DS Memory Control - VRAM](https://problemkaputt.de/gbatek.htm#dsmemorycontrolvram) |
| Texture formats | 7: 4, 16 and 256 colours, 4x4 compressed, two with transparency levels (A3I5, A5I3), direct colour | [DS 3D Texture Formats](https://problemkaputt.de/gbatek.htm#ds3dtextureformats) |
| Texture sizes | 8 to 1024 pixels per side, powers of two | [DS 3D Texture Attributes](https://problemkaputt.de/gbatek.htm#ds3dtextureattributes) |
| Lights | 4 directional | [DS 3D Polygon Attributes](https://problemkaputt.de/gbatek.htm#ds3dpolygonattributes) |
| Fog, toon, edges | 32-entry fog table; 32-entry toon table; 8 edge colours | [DS 3D Toon, Edge, Fog, Alpha-Blending, Anti-Aliasing](https://problemkaputt.de/gbatek.htm#ds3dtoonedgefogalphablendingantialiasing) |
| Matrix stack | position: 31 entries; projection and texture: 1 | [DS 3D Matrix Stack](https://problemkaputt.de/gbatek.htm#ds3dmatrixstack) |
| Display capture | main engine only; up to 256x192 into one of banks A-D | [DS Video Capture and Main Memory Display Mode](https://problemkaputt.de/gbatek.htm#dsvideocaptureandmainmemorydisplaymode) |

## Sound, input and saves

| What | Value | Source |
|---|---|---|
| Sound channels | 16; every one plays 8-bit, 16-bit or IMA-ADPCM (4-bit) samples; 8-13 also square waves, 14-15 noise | [DS Sound Channels 0..15](https://problemkaputt.de/gbatek.htm#dssoundchannels015) |
| Who can play sound | the ARM7 only | as above |
| Output | 32,768 samples a second, 10 bits | [DS Sound Control Registers](https://problemkaputt.de/gbatek.htm#dssoundcontrolregisters) |
| Microphone | 12 bits, read by the ARM7 through the touch screen controller | [DS Touch Screen Controller (TSC)](https://problemkaputt.de/gbatek.htm#dstouchscreencontrollertsc) |
| Buttons | 12 (the + pad's four, A, B, X, Y, L, R, Start, Select), plus pen down and the lid | [DS Keypad](https://problemkaputt.de/gbatek.htm#dskeypad) |
| Who reads X, Y, pen and lid | the ARM7 only | as above |
| Touch screen | the bottom screen only, one point at a time, as two 12-bit readings | [DS Touch Screen Controller (TSC)](https://problemkaputt.de/gbatek.htm#dstouchscreencontrollertsc) |
| Touch calibration | two taps from System Settings, each kept as a reading and its pixel in the firmware | [DS Firmware User Settings](https://problemkaputt.de/gbatek.htm#dsfirmwareusersettings) |
| Cartridge save chips | EEPROM 0.5, 8, 64, 128 KB; FRAM 8, 32 KB; flash 256 KB to 8 MB | [DS Cartridge Backup](https://problemkaputt.de/gbatek.htm#dscartridgebackup) |
| A store of save data (duality: write, rename, rename, remove) | 2.5 ms for 42 bytes in melonDS with an SD card image; a DSi's card: measurement pending | measured, `examples/course/11-input-save` README |
