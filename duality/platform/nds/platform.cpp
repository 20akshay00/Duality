// DS implementation of the platform interface.

#include "duality/platform/three_d/geometry_list.h"
#include "duality/platform/three_d/gx_command.h"
#include "duality/platform/three_d/late_swap.h"
#include "duality/platform/platform.h"
#include "duality/platform/screen_plan.h"
#include "duality/platform/vram_recipe.h"

#include "duality/core/assert.h"
#include "duality/core/debug.h"
#include "duality/platform/frame_safe_allocator.h"
#include "duality/platform/nds/vblank_wait.h"
#include "duality/platform/vram_write_queue.h"
#if defined(DL_LINK)
#include "duality/platform/nds/dsi_link/debug_link.h"
#elif defined(DL_START_PROGRAMS)
#include "duality/platform/nds/dsi_link/resident_loader.h"
#endif

#include <initializer_list>
#include <nds.h>

#include <algorithm>
#include <cstring>

using input::Button;

// input::Button deliberately mirrors the DS keypad bits; check that it does.
static_assert(uint32_t(Button::A) == KEY_A && uint32_t(Button::B) == KEY_B);
static_assert(uint32_t(Button::Select) == KEY_SELECT && uint32_t(Button::Start) == KEY_START);
static_assert(uint32_t(Button::Right) == KEY_RIGHT && uint32_t(Button::Left) == KEY_LEFT);
static_assert(uint32_t(Button::Up) == KEY_UP && uint32_t(Button::Down) == KEY_DOWN);
static_assert(uint32_t(Button::R) == KEY_R && uint32_t(Button::L) == KEY_L);
static_assert(uint32_t(Button::X) == KEY_X && uint32_t(Button::Y) == KEY_Y);

namespace platform {

namespace {

// The display draws 263 scanlines per frame: 192 visible, then 71 of VBlank.
// REG_VCOUNT is the line currently being drawn, so it doubles as a clock.
constexpr int LINES_PER_FRAME = 263;
// The engine's clock, in ticks of the bus clock (BUS_CLOCK a second). It is libnds's system counter, which counts
// every 64th of them (2 us) with timer 3 from the start of the program; timer 2 runs what libnds and dswifi
// time by it. Safe in an interrupt, and wraps around like any uint32_t: subtract two of them.
uint32_t busTicks() { return uint32_t(systemCounterGetTicks()) * 64; }

constexpr uint32_t FRAME_TICKS = 355 * 6 * LINES_PER_FRAME; // at BUS_CLOCK: 355 dots a line, 6 ticks each
constexpr int VBLANK_START = 192;
constexpr uint32_t BUTTON_BITS = 0x0FFF; // KEY_A ... KEY_Y

const ScreenLayout LAYOUT{}; // 256x192 screens, 64 px gap (see display_state.h)

OamState *oamFor(Engine screen) { return screen == Engine::Main ? &oamMain : &oamSub; }
uint16_t *spritePaletteFor(Engine screen) { return screen == Engine::Main ? SPRITE_PALETTE : SPRITE_PALETTE_SUB; }
uint16_t *bgPaletteFor(Engine screen) { return screen == Engine::Main ? BG_PALETTE : BG_PALETTE_SUB; }

// The VRAM recipe (platform/vram_recipe.h): which bank is for what. Everything below asks it
// (assignVram, extPaletteHome); only setBank writes a bank's register.
VramRecipe recipe = VramRecipe::twoD();
VramAssignment vram = assignVram(recipe);

// VRAMCNT_A..G at 0x04000240-246, H and I at 0x04000248-249 (0x247 is WRAMCNT).
void setBank(int bank, uint8_t control)
{
    const uintptr_t address = 0x04000240u + unsigned(bank) + (bank >= 7 ? 1u : 0u);
    *reinterpret_cast<volatile uint8_t *>(address) = control;
}
// A bank lent to the CPU for a copy into it, and given back.
volatile uint16_t *lendBank(int bank)
{
    setBank(bank, BANK_CONTROL_CPU);
    return reinterpret_cast<volatile uint16_t *>(bankCpuAddress(bank));
}
void returnBank(int bank) { setBank(bank, bankControl(bank, recipe.banks[bank])); }

// Background VRAM, per screen (with the 2D recipe: bank B on the top screen, C on the
// bottom), laid out by the screen's plan (platform/screen_plan.h, layoutVram). Display mode 5: BG0 and BG1 are text
// layers (debug text, labels), BG2 and BG3 extended rotation layers: tiled (Image: 512x512-
// pixel maps, 64x64 entries of 16 bits, tiles from the screen's pool) or 8bpp bitmaps (Bitmap,
// 256x256). The standard plan's layout:
//   0 KB    BG0's tiles (debug font, 3 KB)                tile base 0 (16 KB units)
//   4 KB    BG0's map (2 KB),  6 KB  BG1's map (2 KB)     map bases 2 and 3 (2 KB units)
//   8 KB    BG2's map (8 KB)                              map base 4
//   16 KB   BG1's tiles (labels, up to 1024 x 32 B)       tile base 1
//   48 KB   BG3's map (8 KB)                              map base 24
//   64 KB   image tiles, shared by BG2 and BG3            tile base 4
//           (1024 x 64 B, to the end of the bank)
int bgIds[ENGINE_COUNT][BG_LAYERS]; // libnds background ids (bgInit / bgInitSub)
int imageIds[ENGINE_COUNT][IMAGE_LAYERS];
ScreenPlan plans[ENGINE_COUNT];
VramLayout layouts[ENGINE_COUNT];

// The tile pool's first byte (tile 0: the blank tile of empty cells).
uint8_t *poolFor(int s)
{
    uint8_t *bank = reinterpret_cast<uint8_t *>(s == 0 ? BG_GFX : BG_GFX_SUB);
    return bank + layouts[s].poolBase * 16 * 1024;
}
bool hasRole(int s, int bg, LayerRole role) { return plans[s].roles[bg] == role; }
// BG0 / BG1 hold text (debug text or labels): otherwise their VRAM is someone else's.
bool holdsText(int s, int bg) { return plans[s].roles[bg] == LayerRole::Debug || plans[s].roles[bg] == LayerRole::Labels; }

// What each map in VRAM holds now, so present() copies only maps that changed.
BgMap shownMaps[ENGINE_COUNT][BG_LAYERS];

// Whether two maps are equal, 16 bytes a turn. present() asks for four maps every frame, nearly always equal,
// and libnds's memcmp goes byte by byte: that took 1.5 ms a frame in melonDS.
DL_HOT bool sameMap(const BgMap &a, const BgMap &b);
bool sameMap(const BgMap &a, const BgMap &b)
{
    static_assert(sizeof(BgMap) % 16 == 0);
    typedef uint32_t __attribute__((may_alias)) Word; // the cells are 16-bit
    const Word *x = reinterpret_cast<const Word *>(&a), *y = reinterpret_cast<const Word *>(&b);
    for (const Word *end = x + sizeof(BgMap) / 4; x < end; x += 4, y += 4)
        if ((x[0] ^ y[0]) | (x[1] ^ y[1]) | (x[2] ^ y[2]) | (x[3] ^ y[3]))
            return false;
    return true;
}
uint32_t shownImageVersions[ENGINE_COUNT][IMAGE_LAYERS]; // 0: the blank maps of init()


// An extended rotation layer's placement: BGxPA-PD, BGxX, BGxY (16 bytes from 0x04000020 for
// BG2, 0x04000030 for BG3; the sub engine's 0x1000 on).
void writeImagePlacement(Engine screen, int layer, const ImagePlacement &image)
{
    const uintptr_t base = 0x04000020u + 0x10u * unsigned(layer) + (screen == Engine::Sub ? 0x1000u : 0u);
    volatile int16_t *matrix = reinterpret_cast<volatile int16_t *>(base);
    matrix[0] = image.pa;
    matrix[1] = image.pb;
    matrix[2] = image.pc;
    matrix[3] = image.pd;
    volatile int32_t *ref = reinterpret_cast<volatile int32_t *>(base + 8);
    ref[0] = image.refX;
    ref[1] = image.refY;
}

// The image tile pool of each screen, in tiles. Tile 0 stays blank.
FrameSafeAllocator<IMAGE_TILES> imageVram[ENGINE_COUNT];

// Extended background palettes, kept like the sprite ones: in RAM, copied during
// VBlank. Each image palette goes into the slots of both BG2 and BG3 (slots 2
// and 3), so an image may be on either layer. Which bank holds a slot is the recipe's
// (with the 2D recipe: bank G the top screen's slots 2-3, bank H the bottom screen's 0-3).
uint16_t bgExtPalettes[ENGINE_COUNT][16][256];
uint16_t bgExtDirty[ENGINE_COUNT] = {0xFFFF, 0xFFFF};

void copyBgExtPalettes()
{
    for (int s = 0; s < ENGINE_COUNT; s++)
    {
        if (!bgExtDirty[s])
            continue;
        const BankUse use = s == 0 ? BankUse::MainBgExtPalettes : BankUse::SubBgExtPalettes;
        for (int slot = 2; slot <= 3; slot++)
        {
            const ExtPaletteHome home = extPaletteHome(recipe, use, slot);
            if (home.bank < 0)
                continue; // no Image layers on this screen (layoutVram refuses them)
            volatile uint16_t *to = lendBank(home.bank) + home.byteOffset / 2;
            for (int p = 0; p < 16; p++)
                if (bgExtDirty[s] & (1u << p))
                    for (int i = 0; i < 256; i++)
                        to[p * 256 + i] = bgExtPalettes[s][p][i];
            returnBank(home.bank);
        }
        bgExtDirty[s] = 0;
    }
}

// The normal palettes (256 background and 256 sprite colours per screen): changes kept
// here and copied during VBlank (present), like the extended ones, so a colour changed
// every frame (a tint being tweened) never changes halfway down the picture. One dirty
// bit per 16 colours.
uint16_t normalPalettes[ENGINE_COUNT][2][256]; // [screen][0 background, 1 sprites]
uint16_t normalDirty[ENGINE_COUNT][2] = {};

void setNormalPalette(Engine screen, int which, int first, const uint16_t *colors, int count)
{
    for (int i = 0; i < count && first + i < 256; i++)
    {
        normalPalettes[int(screen)][which][first + i] = colors[i];
        normalDirty[int(screen)][which] |= uint16_t(1u << ((first + i) >> 4));
    }
}

void copyNormalPalettes()
{
    for (int s = 0; s < ENGINE_COUNT; s++)
        for (int which = 0; which < 2; which++)
        {
            const uint16_t dirty = normalDirty[s][which];
            if (!dirty)
                continue;
            uint16_t *to = which == 0 ? bgPaletteFor(Engine(s)) : spritePaletteFor(Engine(s));
            for (int bank = 0; bank < 16; bank++)
                if (dirty & (1u << bank))
                    for (int i = bank * 16; i < bank * 16 + 16; i++) // 16-bit CPU writes: no cache issue
                        to[i] = normalPalettes[s][which][i];
            normalDirty[s][which] = 0;
        }
}

// Sprite VRAM (with the 2D recipe: bank A on the top screen, D on the bottom), in
// 128-byte blocks, as much as the recipe gives (the allocator's limit). The engine
// allocates it itself (not libnds' oamAllocateGfx) so that all frames of a texture sit
// in one run.
FrameSafeAllocator<SPRITE_BLOCKS> spriteVram[ENGINE_COUNT];
uint8_t *spriteGfxFor(Engine screen)
{
    return reinterpret_cast<uint8_t *>(screen == Engine::Main ? SPRITE_GFX : SPRITE_GFX_SUB);
}

// G11 (docs/engine-gaps-plan.md): game code runs while the hardware draws the last frame. A run
// freed during the frame stays taken until present() (FrameSafeAllocator); a rewrite of a run the
// shown frame uses waits in this queue for VBlank. Writes into a run allocated this frame go at once.
VramWriteQueue vramWrites[ENGINE_COUNT];
// Bytes of queued rewrites present() copies a VBlank; the rest wait for the next. VBlank is about
// 4.5 ms (71 lines) and the registers, OAM, palettes and label tiles come first. Measured in melonDS
// (examples/vram_swap, 2026-12-12): 12 KB took 465 us, 8 lines (about 1.5 KB a line), so the full
// budget is about 21 lines, under a third of VBlank.
constexpr uint32_t VBLANK_WRITE_BYTES = 32 * 1024;

// An allocation found room only by releasing the runs freed this frame, which the shown frame may
// still use: the screen goes black at once for the rest of the frame (master brightness; the next
// present() writes the frame's own brightness again) rather than show the new art drawn into the old.
void blankForFrame(Engine screen)
{
    setBrightness(screen == Engine::Main ? 1 : 2, -16);
    debug::log("VRAM: %s screen blanked for a frame (the frame's new art didn't fit beside the art it replaced)",
               screen == Engine::Main ? "top" : "bottom");
}

int allocateFrameSafe(FrameSafeAllocator<SPRITE_BLOCKS> &books, Engine screen, int count)
{
    bool released = false;
    const int first = books.allocate(count, &released);
    if (released)
        blankForFrame(screen);
    return first;
}

void queueVramWrite(Engine screen, uint8_t *to, const uint8_t *from, uint32_t bytes)
{
    const bool queued = vramWrites[int(screen)].add(to, from, bytes);
    DL_ASSERT(queued, "VRAM: more than %d in-place art changes in one frame (%s screen)", VramWriteQueue::CAPACITY,
              screen == Engine::Main ? "top" : "bottom");
}

// Extended sprite palettes (16 x 256 colours per screen; with the 2D recipe bank F on
// the top screen, I on the bottom). While a bank is mapped as palette memory the CPU
// can't reach it, so changes are kept here and copied during VBlank (present), with the
// bank lent to the CPU for a moment.
uint16_t extPalettes[ENGINE_COUNT][16][256];
uint16_t extDirty[ENGINE_COUNT] = {0xFFFF, 0xFFFF}; // one bit per palette; all at start (VRAM isn't cleared)

// During VBlank: changed extended palettes into the recipe's bank for them.
void copyExtPalettes()
{
    for (int s = 0; s < ENGINE_COUNT; s++)
    {
        if (!extDirty[s])
            continue;
        const ExtPaletteHome home =
            extPaletteHome(recipe, s == 0 ? BankUse::MainSpriteExtPalettes : BankUse::SubSpriteExtPalettes, 0);
        if (home.bank >= 0) // none: no 8bpp sprites on this screen (Texture::acquire refuses them)
        {
            volatile uint16_t *bank = lendBank(home.bank);
            for (int p = 0; p < 16; p++)
                if (extDirty[s] & (1u << p))
                    for (int i = 0; i < 256; i++) // 16-bit CPU writes: VRAM ignores 8-bit ones; no cache issue
                        bank[p * 256 + i] = extPalettes[s][p][i];
            returnBank(home.bank);
        }
        extDirty[s] = 0;
    }
}

SpriteSize spriteSize(int width, int height)
{
    switch ((width << 8) | height)
    {
    case (8 << 8) | 8:   return SpriteSize_8x8;
    case (16 << 8) | 16: return SpriteSize_16x16;
    case (32 << 8) | 32: return SpriteSize_32x32;
    case (64 << 8) | 64: return SpriteSize_64x64;
    case (16 << 8) | 8:  return SpriteSize_16x8;
    case (32 << 8) | 8:  return SpriteSize_32x8;
    case (32 << 8) | 16: return SpriteSize_32x16;
    case (64 << 8) | 32: return SpriteSize_64x32;
    case (8 << 8) | 16:  return SpriteSize_8x16;
    case (8 << 8) | 32:  return SpriteSize_8x32;
    case (16 << 8) | 32: return SpriteSize_16x32;
    case (32 << 8) | 64: return SpriteSize_32x64;
    }
    DL_PANIC("%dx%d is not a hardware sprite size", width, height);
}

// The DMA channels (docs/learning/3d.html, section 4b): 0 and 1 the line tables (HBlank, one per
// engine), 2 the backdrop per line, 3 shared by the copies into VRAM (libnds' dmaCopy, the echo)
// and the 3D command list. The list's DMA runs at the end of a frame, from just before present()
// waits for VBlank (the CPU is idle then) until it is sent, normally before VBlank; present()
// waits for it before returning, and every other user of channel 3 waits for it first, so the
// two never meet. libnds functions that copy with dmaCopy (oamUpdate) take channel 3 without
// waiting: copy with the CPU instead (copySpriteTable).
//
// The list goes out in segments (geometry_list.h: its own words, a mesh's words from the ROM
// data, ...), one DMA each. Each DMA raises the DMA 3 interrupt when it ends, and the handler
// starts the next segment, so the CPU sleeps through the send in its VBlank wait. Between two
// segments the channel is idle for a moment: `geometrySending` (not dmaBusy) says when the whole
// list is out.
constexpr uint8_t GEOMETRY_DMA = 3;
// Volatile: shared with the interrupt handler, so the compiler may not move them past the DMA's
// register writes.
const GeometryList *volatile sendingList = nullptr;
volatile int nextSegment = 0;
volatile bool geometrySending = false;
volatile uint32_t sendStart = 0;        // busTicks() at the first segment
volatile uint32_t lastSendTicks = 0;    // the last finished send (platform::geometrySendTicks)
// A sent list's SWAP_BUFFERS holds the geometry engine until the next VBlank: tests sent meanwhile would
// wait behind it (runGeometryTests). Set when a send ends, cleared by VBlank.
volatile bool swapWaiting = false;
// For LateSwap: when VBlank last began, and how long the engine worked on the last list (from the send's
// start or, for one held up by the last swap, from the VBlank that let it go).
volatile uint32_t lastVBlankTicks = 0;
volatile uint32_t lastEngineTicks = 0;
LateSwap lateSwap;
bool listLeftOut = false; // this frame's list wasn't sent: the next frame must run, to show its picture
// platform::threeDLoad's readings: RAM_COUNT when a send ends (the counters reset just after the
// next VBlank, too soon to read there), RDLINES_COUNT and DISP3DCNT's flags in VBlank.
volatile uint16_t keptPolygons = 0, keptVertices = 0;
uint8_t bufferedLines = 46;
uint16_t loggedFlags = 0; // the same, since the last reportFrameSecond (its log line; threeDLoad's are the game's)
uint16_t loadFlags = 0; // gx_control::LINE_UNDERFLOW | RAM_OVERFLOW seen since threeDLoad
// runGeometryTests' waits since the last reportFrameSecond, logged there when one was slow.
uint32_t testCalls = 0, slowTests = 0, slowestTestTicks = 0;

// A send takes a few ms; past 100 ms it has stopped for good: the game would hang here. Stop with the
// hardware's state instead: GXSTAT (bits 16-24 the FIFO's fill, 26 empty, 27 busy), how far the list got,
// DMA 3's control (bit 31 running, 30 the interrupt, the low bits the count of whichever copy ran last).
// It found the hang copySpriteTable fixes: GXSTAT idle and empty, DMA 3 a 512-halfword copy, not the list.
void stuckSending(uint32_t start)
{
    if (busTicks() - start < BUS_CLOCK / 10)
        return;
    const GeometryList *list = sendingList;
    const int index = nextSegment;
    DL_PANIC("3D list not sent after 100 ms. GXSTAT 0x%08lx, DMA3 0x%08lx; segment %d of %d (%d words); "
             "%d words in all; polygons %d, vertices %d in RAM",
             (unsigned long)GFX_STATUS, (unsigned long)DMA_CR(GEOMETRY_DMA), index - 1,
             list ? list->segmentCount() : -1,
             list && index > 0 ? int(list->segment(index - 1).wordCount) : -1, list ? list->wordCount() : -1,
             int(GFX_POLYGON_RAM_USAGE), int(GFX_VERTEX_RAM_USAGE));
}

// The sprite table (1 KB) into OAM by the CPU, 256 words, never libnds' oamUpdate: that copies with DMA 3
// without waiting. When a heavy frame's 3D list was still going out after VBlank (the wizard game, casting
// into burning brambles, 2026-12-12), its copy took channel 3 from the list mid-segment; the list's
// interrupt never came, the next segments were never started and the game hung in waitForGeometryDma.
void copySpriteTable(const OamState &oam, uint16_t *destination)
{
    const uint32_t *from = reinterpret_cast<const uint32_t *>(oam.oamMemory);
    volatile uint32_t *to = reinterpret_cast<volatile uint32_t *>(destination);
    for (int i = 0; i < int(128 * sizeof(SpriteEntry) / 4); i++)
        to[i] = from[i];
}

void waitForGeometryDma()
{
    const uint32_t start = busTicks();
    while (geometrySending) // the interrupt starts the remaining segments meanwhile
        stuckSending(start);
    while (dmaBusy(GEOMETRY_DMA))
        stuckSending(start);
}

// Starts the next segment that has words (a count of 0 would make the DMA send 2^21 words).
// False when none is left.
bool startNextSegment()
{
    const GeometryList &list = *sendingList;
    while (nextSegment < list.segmentCount())
    {
        const int index = nextSegment;
        nextSegment = index + 1; // (no ++ on a volatile: deprecated in C++20)
        const GeometrySegment s = list.segment(index);
        if (s.wordCount == 0)
            continue;
        dmaSetParams(GEOMETRY_DMA, s.words, const_cast<uint32_t *>(&GFX_FIFO),
                     DMA_FIFO | DMA_IRQ_REQ | uint32_t(s.wordCount));
        return true;
    }
    return false;
}

// IRQ_DMA3: a segment has gone into the FIFO.
void geometrySegmentSent()
{
    if (!geometrySending || startNextSegment())
        return;
    const uint32_t now = busTicks(), whole = now - sendStart, sinceVBlank = now - lastVBlankTicks;
    lastSendTicks = whole;
    lastEngineTicks = sinceVBlank < whole ? sinceVBlank : whole;
    keptPolygons = GFX_POLYGON_RAM_USAGE;
    keptVertices = GFX_VERTEX_RAM_USAGE;
    swapWaiting = true;
    geometrySending = false;
}

// The one way the engine copies CPU-written data into VRAM. DMA reads RAM
// directly and doesn't see the ARM9 data cache, so the source must be flushed
// first or real hardware copies stale bytes. (melonDS doesn't emulate the
// cache, so skipping this would look fine in the emulator.)
// DMA can't read the TCMs either, and the stack is in DTCM: data built in a local
// buffer (the Keyboard's tiles) is copied by the CPU instead, 16 bits at a time
// (VRAM ignores 8-bit writes; the source may be unaligned).
void copyToVram(const void *source, void *vram, uint32_t bytes)
{
    waitForGeometryDma(); // channel 3 (dmaCopy's) may still be sending the 3D list
    if (!memBufferIsInMainRam(source, bytes))
    {
        const uint8_t *s = static_cast<const uint8_t *>(source);
        volatile uint16_t *d = static_cast<volatile uint16_t *>(vram);
        for (uint32_t i = 0; i + 1 < bytes; i += 2)
            d[i / 2] = uint16_t(s[i] | s[i + 1] << 8);
        return;
    }
    DC_FlushRange(source, bytes);
    dmaCopy(source, vram, bytes);
}

// The changed parts of an Image layer's map (imageMapCopy): runs of whole rows by DMA, then
// columns by the CPU, 16 bits at a time (a column is 64 entries 128 bytes apart). A scroll by
// a cell changes one row or column (F8's ring), so this is a few hundred bytes, not the map.
void copyImageMap(const ImageMap &map, ImageMapCopy copy, uint16_t *vram)
{
    for (int row = 0; row < IMAGE_MAP_CELLS;)
    {
        if (!(copy.rows >> row & 1))
        {
            row++;
            continue;
        }
        int end = row + 1;
        while (end < IMAGE_MAP_CELLS && copy.rows >> end & 1)
            end++;
        copyToVram(map.cells[row], vram + row * IMAGE_MAP_CELLS, uint32_t(end - row) * sizeof map.cells[0]);
        row = end;
    }
    for (int col = 0; col < IMAGE_MAP_CELLS; col++)
        if (copy.cols >> col & 1)
        {
            volatile uint16_t *d = vram + col;
            for (int row = 0; row < IMAGE_MAP_CELLS; row++)
                d[row * IMAGE_MAP_CELLS] = map.cells[row][col];
        }
}

// fx_target bits are BLDCNT's first-target bits, which libnds names BLEND_SRC_*.
static_assert(fx_target::BG0 == BLEND_SRC_BG0 && fx_target::BG3 == BLEND_SRC_BG3);
static_assert(fx_target::OBJ == BLEND_SRC_SPRITE && fx_target::BACKDROP == BLEND_SRC_BACKDROP);

// The line tables' DMA channels, one per engine, and the backdrop's (one screen at a time;
// libnds' dmaCopy uses channel 3).
constexpr uint8_t LINE_DMA[ENGINE_COUNT] = {0, 1};
constexpr uint8_t BACKDROP_DMA = 2;
static_assert(sizeof(LineState) == LINE_WORDS * 4);

// Where a line's registers start: BG0HOFS (display_state.h, LineState).
volatile uint32_t *lineRegisters(Engine screen)
{
    return reinterpret_cast<volatile uint32_t *>(screen == Engine::Main ? 0x04000010u : 0x04001010u);
}

// The per-line registers (docs/learning/compositor.html): line 0's are written in VBlank, all 18
// words; an HBlank DMA writes each next line's at the end of the line before, from the table,
// into the same registers each time (the destination reloads): 13 words (scroll, placement,
// window edges) or all 18 (the window rules, mosaic and blending too: table.words). The DMA
// is stopped and armed again every frame, so its source starts at line 1 again. Not stated by
// GBATEK for the DS: that a write in HBlank takes effect on the next line (as on the GBA);
// docs/learning/transitions.html, section 5. Without a table, the image layers' placement is written
// once (and the text layer's scroll by bgUpdate).
//
// The DMAs are armed by the VBlank interrupt itself (vblankLines), every frame, from the
// newest complete set of tables: arming must happen before line 0 is drawn, and the main loop
// can be late (a frame that took longer than 1/60 s, or another interrupt, such as the music
// stream's, running into VBlank). A frame the main loop misses then shows the last tables
// again; without a new arming the DMA would run on past the table's end through whatever
// memory follows (a frame of scattered garbage). The tables are staged by present before it
// waits for VBlank (prepareLines): packed to their words a line (a DMA's source only steps
// forward) and flushed from the cache. Two sets: the interrupt arms the one present last
// handed over (publishedSet); present stages the next into the other (never the one being
// read: armedSet).
//
// A backdrop colour per line (table.hasBackdrop): one more HBlank DMA (BACKDROP_DMA), of one
// halfword into palette entry 0; the first screen that asks gets it. Without one, entry 0 is
// the palette's again.
struct StagedLines
{
    uint32_t line0[LINE_WORDS];       // line 0: all 18 words, written directly
    uint32_t words[193 * LINE_WORDS]; // lines 0..192 packed, `count` words each
    uint16_t backdrop[193];
    ImagePlacement placements[IMAGE_LAYERS]; // without a table: the image layers' placement
    int count = 0;                    // words a line; 0: no table this frame
    bool hasBackdrop = false;
};
StagedLines staged[2][ENGINE_COUNT];
volatile int publishedSet = 0; // the set the next VBlank arms (present hands it over)
volatile int armedSet = 0;     // the set the DMAs read this frame
volatile int backdropScreen = -1; // the screen that has the backdrop DMA this frame, or -1
volatile uint32_t vblanks = 0;    // VBlanks since start (vblankCount)

// --- Dual-screen 3D (3D-15, docs/learning/3d.html section 6; the recipe's CaptureBanks) ---------------------------
//
// The 3D engine draws the two engines' scenes on alternate frames; neither engine changes screens.
// On a main-engine frame BG0 shows the 3D live and display capture copies it into the MainCapture
// bank (lent to the CPU); on a sub-engine frame the main engine's BG2 shows that bank instead, and
// the picture is captured into the SubCapture bank. The sub engine's BG2 is one 16-bit line (in
// its background memory, VramLayout::threeDLineOffset) repeated on every screen line (PD 0): an
// HBlank DMA copies line n + 1 of the SubCapture bank into it at line n's end, line 0 in VBlank.
// On a sub-engine frame line n + 1 isn't captured yet, so the bottom screen still shows the last
// picture: each sub-engine picture is shown on the two frames after it is drawn. The DMA
// takes the backdrop's channel: no backdrop gradients with dual-screen 3D. Proved first by the
// raw probe in hardware_probes/dual_3d.
//
// Render-to-texture (3D-16, docs/learning/3d.html section 6b; the recipe's ViewportCapture) works the same way
// on the main side: on a SubViewport's frame the main engine shows its last picture on BG2, the 3D
// engine draws the viewport in the screen's top left 128 x 128, and display capture copies that square
// into the viewport's 32 KB in the ViewportCapture bank (the CPU's on those frames, a texture slot on
// the others: a bank being written can't be read as a texture).
constexpr uint8_t THREE_D_LINE_DMA = BACKDROP_DMA;
bool threeDOn = false;                        // the 3D engine is powered and drawing (setThreeD)
CaptureBanks captures;                        // the recipe's; mainBank -1: no capture each frame
volatile uint16_t *subLine = nullptr;         // the sub engine's 3D line (its BG2 bitmap's row)
uint8_t subLineRow = 0;                       // which row of the BG2 bitmap it is
// Whose picture the 3D engine draws now (Engine::Main or Sub, or VIEWPORT_PICTURE + a SubViewport's
// place), and the lists sent but not yet swapped in (oldest first): a list swaps in at the first
// VBlank after all of it is in the FIFO.
constexpr uint8_t VIEWPORT_PICTURE = 2;
// Multipass (the recipe's MultipassCapture): the two halves of one picture, on two frames.
constexpr uint8_t LEFT_HALF_PICTURE = VIEWPORT_PICTURE + VIEWPORT_COUNT;
constexpr uint8_t RIGHT_HALF_PICTURE = LEFT_HALF_PICTURE + 1;
bool captureIntoMainBank = false; // multipass: the pair being drawn goes into the MainCapture bank, else the other
volatile uint8_t shownPicture = uint8_t(Engine::Main);
volatile uint8_t queuedPictures[2];
volatile int queuedCount = 0;

// Before VBlank: the list just sent draws `picture`.
void queuePicture(uint8_t picture)
{
    if (queuedCount == 2) // (can't happen: a send waits for the last one; keep the newest)
    {
        queuedPictures[0] = queuedPictures[1];
        queuedCount = 1;
    }
    queuedPictures[queuedCount] = picture;
    queuedCount = queuedCount + 1;
}

// BG2's placement with dual-screen 3D, whatever the renderer gave it: the main engine shows its
// capture as it is; the sub engine repeats its line.
void placeDualBg2(Engine screen, ImagePlacement &p)
{
    p = screen == Engine::Main ? ImagePlacement{} : ImagePlacement{256, 0, 0, 0, 0, int32_t(subLineRow) << 8};
}

// In the VBlank interrupt: the list swapped in now, if one is. At most one list swaps in at a VBlank: an
// older one still queued, else the newest if it is all sent. (Its last words may still be in the FIFO:
// they take microseconds; a list that ends just before VBlank can be judged swapped a frame early.
// docs/learning/3d.html section 6.) False: the 3D engine draws the last list again.
bool swapInPicture()
{
    if (queuedCount == 2 || (queuedCount == 1 && !geometrySending))
    {
        shownPicture = queuedPictures[0];
        queuedPictures[0] = queuedPictures[1];
        queuedCount = queuedCount - 1;
        return true;
    }
    return false;
}

// Multipass, in the VBlank interrupt (hardware_probes/multipass, docs/learning/3d.html section 6b): the left
// half is captured alone; the right half is captured blended at 16/16 with the bank itself, and the halves
// don't overlap, so the sum is the picture. BG0 (the live 3D) stays off: BG2 shows the other bank, the last
// whole picture, and the two banks swap when a new left half starts. The HUD is never captured.
void captureHalf()
{
    const bool fresh = swapInPicture();
    const uint8_t shown = shownPicture;
    const int mainBank = captures.mainBank, otherBank = captures.multipassBank;
    if (fresh && shown == LEFT_HALF_PICTURE)
    {
        captureIntoMainBank = !captureIntoMainBank;
        const int capturing = captureIntoMainBank ? mainBank : otherBank;
        const int showing = captureIntoMainBank ? otherBank : mainBank;
        setBank(capturing, BANK_CONTROL_CPU); // first: never two banks at BG2's place
        setBank(showing, bankControl(showing, recipe.banks[mainBank]));
    }
    const int bank = captureIntoMainBank ? mainBank : otherBank;
    REG_DISPCNT = (REG_DISPCNT & ~uint32_t(DISPLAY_BG0_ACTIVE | DISPLAY_VRAM_BANK(3))) | DISPLAY_BG2_ACTIVE |
                  DISPLAY_VRAM_BANK(unsigned(bank)); // the bank capture source B reads
    // A half drawn again (no new list: the game took longer than a frame) is not captured: the right half
    // would be added twice.
    if (!fresh || (shown != LEFT_HALF_PICTURE && shown != RIGHT_HALF_PICTURE))
    {
        REG_DISPCAPCNT = 0;
        return;
    }
    if (shown == LEFT_HALF_PICTURE)
    {
        REG_DISPCAPCNT = DCAP_ENABLE | DCAP_MODE(DCAP_MODE_A) | DCAP_SRC_A(DCAP_SRC_A_3DONLY) |
                         DCAP_SIZE(DCAP_SIZE_256x192) | DCAP_BANK(unsigned(bank));
        return;
    }
    // The left pass also drew x = 128 (measured on the DSi and in melonDS: both halves were added there).
    // Its capture ended at line 191; clear the column before the blend reads it.
    volatile uint16_t *left = reinterpret_cast<volatile uint16_t *>(bankCpuAddress(bank));
    for (int y = 0; y < 192; y++)
        left[y * 256 + 128] = 0;
    REG_DISPCAPCNT = DCAP_ENABLE | DCAP_MODE(DCAP_MODE_BLEND) | DCAP_SRC_A(DCAP_SRC_A_3DONLY) |
                     DCAP_SRC_B(DCAP_SRC_B_VRAM) | DCAP_A(16) | DCAP_B(16) | DCAP_SIZE(DCAP_SIZE_256x192) |
                     DCAP_BANK(unsigned(bank));
}

// In the VBlank interrupt: set up the frame about to be drawn for the picture it shows.
void captureFrame()
{
    swapInPicture();
    const uint8_t shown = shownPicture;
    const bool mainFrame = shown == uint8_t(Engine::Main);
    const bool viewportFrame = shown >= VIEWPORT_PICTURE;
    setBank(captures.mainBank, mainFrame ? BANK_CONTROL_CPU : bankControl(captures.mainBank, recipe.banks[captures.mainBank]));
    if (captures.viewportBank >= 0)
        setBank(captures.viewportBank, viewportFrame ? BANK_CONTROL_CPU
                                                     : bankControl(captures.viewportBank, recipe.banks[captures.viewportBank]));
    uint32_t dispcnt = REG_DISPCNT & ~uint32_t(DISPLAY_BG0_ACTIVE | DISPLAY_BG2_ACTIVE);
    if (mainFrame && hasRole(0, 0, LayerRole::ThreeD))
        dispcnt |= DISPLAY_BG0_ACTIVE;
    if (!mainFrame)
        dispcnt |= DISPLAY_BG2_ACTIVE;
    REG_DISPCNT = dispcnt;
    const int bank = mainFrame ? captures.mainBank : viewportFrame ? captures.viewportBank : captures.subBank;
    REG_DISPCAPCNT = DCAP_ENABLE | DCAP_MODE(DCAP_MODE_A) | DCAP_SRC_A(DCAP_SRC_A_3DONLY) |
                     DCAP_SIZE(viewportFrame ? DCAP_SIZE_128x128 : DCAP_SIZE_256x192) | DCAP_BANK(unsigned(bank)) |
                     DCAP_OFFSET(viewportFrame ? unsigned(shown - VIEWPORT_PICTURE) : 0u); // 32 KB steps
    dmaStopSafe(THREE_D_LINE_DMA);
    if (!subLine)
        return;
    const volatile uint16_t *captured = reinterpret_cast<const volatile uint16_t *>(bankCpuAddress(captures.subBank));
    for (int i = 0; i < THREE_D_LINE_BYTES / 2; i++) // line 0: no HBlank comes before it
        subLine[i] = captured[i];
    dmaSetParams(THREE_D_LINE_DMA, const_cast<const uint16_t *>(captured) + THREE_D_LINE_BYTES / 2,
                 const_cast<uint16_t *>(subLine),
                 DMA_ENABLE | DMA_REPEAT | DMA_START_HBL | DMA_32_BIT | DMA_SRC_INC | DMA_DST_RESET |
                     uint32_t(THREE_D_LINE_BYTES / 4));
}

void prepareLines(int set, Engine screen, const ScreenState &state)
{
    StagedLines &st = staged[set][int(screen)];
    for (int layer = 0; layer < IMAGE_LAYERS; layer++)
        st.placements[layer] = state.images[layer].placement;
    const bool dualBg2 = captures.dualScreen() && (screen == Engine::Main || subLine);
    if (dualBg2)
        placeDualBg2(screen, st.placements[0]);
    if (!state.lines)
    {
        st.count = 0;
        return;
    }
    const LineTable &table = *state.lines;
    st.count = table.words;
    for (int y = 0; y < 193; y++)
    {
        LineState line = table.lines[y];
        if (dualBg2)
            placeDualBg2(screen, line.images[0]);
        if (y == 0)
            std::memcpy(st.line0, &line, sizeof st.line0);
        std::memcpy(&st.words[y * st.count], &line, size_t(st.count) * 4);
    }
    st.hasBackdrop = table.hasBackdrop;
    if (st.hasBackdrop)
        std::memcpy(st.backdrop, table.backdrop, sizeof st.backdrop);
    DC_FlushRange(&st, sizeof st); // written by the CPU: DMA reads RAM, not the cache
}

// Line 0's registers (or, without a table, the image layers' placement).
void writeLine0(Engine screen, const StagedLines &st)
{
    volatile uint32_t *registers = lineRegisters(screen);
    if (st.count == 0)
    {
        for (int layer = 0; layer < IMAGE_LAYERS; layer++)
            writeImagePlacement(screen, layer, st.placements[layer]);
        registers[0] = 0; // BG0HOFS / VOFS: a table's 3D scroll ends with it (nothing else writes them)
        return;
    }
    for (int i = 0; i < LINE_WORDS; i++)
        registers[i] = st.line0[i];
}

// The VBlank interrupt (installed by init).
void vblankLines()
{
    vblanks = vblanks + 1; // (one writer: no read-modify-write on volatile, deprecated in C++20)
    swapWaiting = false;   // the swap happens now
    lastVBlankTicks = busTicks();
    const int set = publishedSet;
    armedSet = set;
    dmaStopSafe(BACKDROP_DMA);
    int backdrop = -1;
    for (int s = 0; s < ENGINE_COUNT; s++)
    {
        const Engine screen = Engine(s);
        const StagedLines &st = staged[set][s];
        dmaStopSafe(LINE_DMA[s]);
        bgPaletteFor(screen)[0] = normalPalettes[s][0][0]; // the backdrop as the palette has it
        writeLine0(screen, st);
        if (st.count == 0)
            continue;
        dmaSetParams(LINE_DMA[s], &st.words[st.count], const_cast<uint32_t *>(lineRegisters(screen)),
                     DMA_ENABLE | DMA_REPEAT | DMA_START_HBL | DMA_32_BIT | DMA_SRC_INC | DMA_DST_RESET | st.count);
        if (st.hasBackdrop && backdrop < 0 && !captures.dualScreen()) // dual-screen 3D has its channel
        {
            backdrop = s;
            bgPaletteFor(screen)[0] = st.backdrop[0];
            dmaSetParams(BACKDROP_DMA, &st.backdrop[1], bgPaletteFor(screen),
                         DMA_ENABLE | DMA_REPEAT | DMA_START_HBL | DMA_16_BIT | DMA_SRC_INC | DMA_DST_RESET | 1);
        }
    }
    backdropScreen = backdrop;
    if (captures.multipass() && threeDOn)
        captureHalf();
    else if (captures.mainBank >= 0 && threeDOn)
        captureFrame();
}

// The windows: which are on (DISPCNT), and what each region shows (WININ: windows 0 and 1;
// WINOUT: outside, and the object window in its high byte). Their edges are in the line
// table; vertically both span the screen (init).
void writeWindows(Engine screen, const WindowState &w)
{
    const bool top = screen == Engine::Main;
    const int on = (w.enabled[0] ? WINDOW_0 : 0) | (w.enabled[1] ? WINDOW_1 : 0) | (w.enabled[2] ? WINDOW_OBJ : 0);
    const int off = (WINDOW_0 | WINDOW_1 | WINDOW_OBJ) & ~on;
    if (top)
    {
        windowEnable(WINDOW(on));
        windowDisable(WINDOW(off));
    }
    else
    {
        windowEnableSub(WINDOW(on));
        windowDisableSub(WINDOW(off));
    }
    (top ? REG_WININ : REG_WININ_SUB) = encodeWindowIn(w);
    (top ? REG_WINOUT : REG_WINOUT_SUB) = encodeWindowOut(w);
}

// Engine effects (display_state.h, ScreenEffects) into one engine's registers, with
// libnds' functions where it has them. Called during VBlank. Mosaic: the sizes here and
// which layers take part (mosaicSizes); which sprites, in OAM (present).
void writeEffects(Engine screen, const ScreenEffects &e)
{
    const bool top = screen == Engine::Main;
    setBrightness(top ? 1 : 2, e.brightness); // 1: the main engine (the top screen), 2: the sub engine

    // One mode per engine: brighten / darken (targets), else alpha blending (the translucent
    // layers). The second targets, what a translucent pixel blends with, are always set: a
    // translucent sprite blends in any mode. The debug text (BG0) takes no part.
    static_assert(BLEND_ALPHA == BLEND_MODE_ALPHA && BLEND_FADE_WHITE == int(ColorEffect::Brighten) << BLEND_MODE_SHIFT);
    (top ? REG_BLDCNT : REG_BLDCNT_SUB) = encodeBlendControl(e); // (no libnds function)
    (top ? REG_BLDY : REG_BLDY_SUB) = BLDY_EVY(e.level);
    (top ? REG_BLDALPHA : REG_BLDALPHA_SUB) = encodeBlendAlpha(e.alpha); // EVA, EVB

    const MosaicSizes sizes = mosaicSizes(e);
    const unsigned m = unsigned(sizes.layers - 1), o = unsigned(sizes.sprites - 1); // libnds takes size - 1, 0..15
    if (top)
    {
        bgSetMosaic(m, m);
        oamSetMosaic(o, o);
    }
    else
    {
        bgSetMosaicSub(m, m);
        oamSetMosaicSub(o, o);
    }
    // Which layers take part (BGxCNT bit 6); sprites are marked in OAM (present).
    const int s = int(screen);
    auto enable = [](int id, bool on) { on ? bgMosaicEnable(id) : bgMosaicDisable(id); };
    enable(bgIds[s][int(BgLayer::Labels)], sizes.layerBits & fx_target::BG1);
    for (int layer = 0; layer < IMAGE_LAYERS; layer++)
        enable(imageIds[s][layer], sizes.layerBits & (fx_target::BG2 << layer));
}

// VRAM ignores 8-bit writes, and memset may use them: clear 32 bits at a time, four words a turn (a
// recipe change clears up to 448 KB of capture banks; 16 bits a turn took about 15 ms in melonDS). Every
// caller's block starts on a word and is whole words long; a last half word is cleared on its own.
void clearVram(void *vram, int bytes)
{
    volatile uint32_t *p = static_cast<volatile uint32_t *>(vram);
    int words = bytes / 4;
    for (; words >= 4; words -= 4, p += 4)
    {
        p[0] = 0;
        p[1] = 0;
        p[2] = 0;
        p[3] = 0;
    }
    for (; words > 0; words--)
        *p++ = 0;
    if (bytes & 2)
        *reinterpret_cast<volatile uint16_t *>(p) = 0;
}

// The 3D engine (docs/learning/3d.html, section 4): powered and shown on the main engine's BG0 while its
// plan gives BG0 the 3D role (DISPCNT bit 3: BG0 shows the 3D picture), off otherwise.
void setThreeD(bool on)
{
    if (on == threeDOn)
        return;
    threeDOn = on;
    waitForGeometryDma();
    if (on)
    {
        powerOn(POWER_3D_CORE | POWER_MATRIX);
        while (GFX_STATUS & GFX_STATUS_BUSY)
            ;
        GFX_STATUS |= GFX_STATUS_MATRIX_STACK_ERROR; // acknowledge: also resets the projection stack
        GFX_CONTROL = gx_control::DEFAULT;
        GFX_CLEAR_COLOR = 0;
        GFX_CLEAR_DEPTH = GX_CLEAR_DEPTH_FAR;
        REG_DISPCNT |= ENABLE_3D;
    }
    else
    {
        REG_DISPCNT &= ~ENABLE_3D;
        powerOff(POWER_3D_CORE | POWER_MATRIX);
    }
}

// The frame's 3D command list into the geometry FIFO: a DMA in "geometry FIFO" mode sends 112
// words whenever the FIFO is less than half full, until the list (SWAP_BUFFERS last) is sent.
// One segment at a time (waitForGeometryDma above); the interrupt starts the rest.
void sendGeometry(const GeometryList &list)
{
    waitForGeometryDma(); // (present waited already: nothing to wait for)
    DC_FlushRange(list.words(), uint32_t(list.wordCount()) * 4); // written by the CPU: DMA reads RAM
    for (int i = 1; i < list.segmentCount(); i += 2) // the called meshes: DMA can't read DTCM or ITCM
    {
        const GeometrySegment s = list.segment(i);
        DL_ASSERT(memBufferIsInMainRam(s.words, size_t(s.wordCount) * 4),
                  "3D command list: a mesh's words at %p are not in main RAM (DMA can't read DTCM: no mesh on the stack)",
                  static_cast<const void *>(s.words));
    }
    sendingList = &list;
    nextSegment = 0;
    sendStart = busTicks();
    geometrySending = true;
    if (!startNextSegment()) // (never: SWAP_BUFFERS is in the last)
        geometrySending = false;
}

// A copy into 3D memory: each bank it touches lent to the CPU, copied, given back.
void writeThreeDMemory(BankUse use, int32_t offset, const uint8_t *data, int32_t bytes)
{
    while (bytes > 0)
    {
        const VramHome home = vramHome(recipe, use, offset);
        DL_ASSERT(home.bank >= 0, "3D %s: no bank holds byte %d with this VRAM recipe",
                  use == BankUse::Textures ? "texture memory" : "texture palettes", int(offset));
        const int32_t n = std::min(bytes, int32_t(home.bytesLeft));
        volatile uint16_t *bank = lendBank(home.bank);
        copyToVram(data, const_cast<uint16_t *>(bank) + home.byteOffset / 2, uint32_t(n));
        returnBank(home.bank);
        offset += n;
        data += n;
        bytes -= n;
    }
}

} // namespace

// A screen's layers as `plan` says (platform/screen_plan.h): each BG set up for its role at
// the bases layoutVram gives, the others hidden; the tile pool emptied (its users upload
// again: Texture::relayout and the others, render/textures/screen_plan_change.h). VRAM isn't cleared
// at power-on or by another plan: each map starts empty and each tile 0 blank.
void setScreenPlan(Engine screen, const ScreenPlan &plan)
{
    const VramLayout layout = layoutVram(plan, vram.engines[int(screen)]);
    DL_ASSERT(layout.ok(), "screen plan (%s engine): %s", screen == Engine::Main ? "main" : "sub", layout.problem);
    const int s = int(screen);
    plans[s] = plan;
    layouts[s] = layout;
    const bool main = screen == Engine::Main;
    auto init = [main](int bg, BgType type, BgSize size, int mapBase, int tileBase) {
        return main ? bgInit(bg, type, size, mapBase, tileBase) : bgInitSub(bg, type, size, mapBase, tileBase);
    };
    // BG0 (debug text) and BG1 (labels): 4bpp text layers, maps 256x256 pixels. A 3D BG0 (the
    // main engine's only) shows the 3D picture, behind all 2D (THREE_D_PRIORITY) until a frame's
    // ThreeDState::priority moves it (sprites drawn as quads).
    const bool threeD = main && plan.roles[0] == LayerRole::ThreeD;
    for (int layer = 0; layer < BG_LAYERS; layer++)
    {
        const bool on = plan.roles[layer] != LayerRole::Off && plan.roles[layer] != LayerRole::ThreeD;
        const int mapBase = on ? layout.mapBase[layer] : 2 + layer, tileBase = on ? layout.tileBase[layer] : layer;
        bgIds[s][layer] = init(layer, BgType_Text4bpp, BgSize_T_256x256, mapBase, tileBase);
        bgSetPriority(bgIds[s][layer], BG_PRIORITY[layer]);
        if (layer == 0 && threeD)
        {
            bgSetPriority(bgIds[s][0], THREE_D_PRIORITY);
            bgShow(bgIds[s][0]);
            continue;
        }
        if (!on)
        {
            bgHide(bgIds[s][layer]);
            continue;
        }
        clearVram(bgGetMapPtr(bgIds[s][layer]), 32 * 32 * 2);
        clearVram(bgGetGfxPtr(bgIds[s][layer]), BG_TILE_BYTES);
        bgShow(bgIds[s][layer]);
        shownMaps[s][layer] = BgMap{};
    }
    // BG2 and BG3: extended rotation layers. Image: maps of 512x512 pixels (64x64 cells: the
    // room a turned window needs), tiles from the pool, nothing outside the map (wrap off);
    // extended palettes (8bpp layers take colours from their slot's 16 palettes). Bitmap: 256x256
    // pixels, a byte each, colours from the normal background palette.
    for (int layer = 0; layer < IMAGE_LAYERS; layer++)
    {
        const int bg = 2 + layer;
        const LayerRole role = plan.roles[bg];
        if (role == LayerRole::ThreeD) // dual-screen 3D, the sub engine's: a 16-bit bitmap whose one row is the line
        {
            const int offset = layout.threeDLineOffset;
            imageIds[s][layer] = init(bg, BgType_Bmp16, BgSize_B16_256x256, offset / (16 * 1024), 0);
            bgSetPriority(imageIds[s][layer], THREE_D_PRIORITY);
            subLineRow = uint8_t(offset % (16 * 1024) / THREE_D_LINE_BYTES);
            subLine = reinterpret_cast<volatile uint16_t *>(0x06200000 + offset);
            clearVram(const_cast<uint16_t *>(subLine), THREE_D_LINE_BYTES);
            bgShow(imageIds[s][layer]);
            continue;
        }
        if (!main && bg == 2)
            subLine = nullptr;
        if (role == LayerRole::Bitmap)
            imageIds[s][layer] = init(bg, BgType_Bmp8, BgSize_B8_256x256, layout.bitmapBase[bg], 0);
        else if (role == LayerRole::Camera) // 256 rows to the hardware: the last 64 are past the engine's memory
            imageIds[s][layer] = init(bg, BgType_Bmp16, BgSize_B16_256x256, layout.bitmapBase[bg], 0);
        else
            imageIds[s][layer] = init(bg, BgType_ExRotation, BgSize_ER_512x512,
                                      role == LayerRole::Image ? layout.mapBase[bg] : 4,
                                      role == LayerRole::Image ? layout.tileBase[bg] : 4);
        bgSetPriority(imageIds[s][layer], IMAGE_PRIORITY[layer]);
        bgWrapOff(imageIds[s][layer]);
        shownImageVersions[s][layer] = 0;
        if (role == LayerRole::Off)
        {
            bgHide(imageIds[s][layer]);
            continue;
        }
        if (role == LayerRole::Image)
            clearVram(bgGetMapPtr(imageIds[s][layer]), IMAGE_MAP_CELLS * IMAGE_MAP_CELLS * 2);
        else
            clearVram(bgGetGfxPtr(imageIds[s][layer]),
                      (role == LayerRole::Camera ? CAMERA_BLOCKS : BITMAP_BLOCKS) * 16 * 1024);
        bgShow(imageIds[s][layer]);
    }
    if (main && captures.mainBank >= 0) // BG2 (Off in the plan) shows the MainCapture bank on the others' frames
    {
        imageIds[s][0] = init(2, BgType_Bmp16, BgSize_B16_256x256, captures.mainBitmapBase, 0);
        bgSetPriority(imageIds[s][0], THREE_D_PRIORITY);
        bgHide(imageIds[s][0]); // captureFrame shows it
    }
    if (main)
        setThreeD(threeD);
    // The pool, empty but for tile 0 (the blank tile of empty cells).
    imageVram[s] = FrameSafeAllocator<IMAGE_TILES>{};
    vramWrites[s].clear(); // the owners upload again (screen_plan_change)
    if (layout.poolTiles > 0)
    {
        imageVram[s].setLimit(layout.poolTiles);
        imageVram[s].allocate(1);
        imageVram[s].presented();
        clearVram(poolFor(s), IMAGE_TILE_BYTES);
    }
    else
        imageVram[s].setLimit(0);
}

// A Camera layer's picture: 96 KB by DMA, 1.5 ms on a DSi (hardware_probes/camera), about a third of VBlank.
void copyCameraPicture(int s, int layer, const ImageLayerState &image)
{
    uint8_t *vram = reinterpret_cast<uint8_t *>(bgGetGfxPtr(imageIds[s][layer]));
    const uint32_t bytes = image.directBitmap ? uint32_t(image.bitmapHeight) * 512 : 0;
    if (image.fresh && bytes < CAMERA_BLOCKS * 16 * 1024) // (only what the copy leaves: no time for both)
        clearVram(vram + bytes, CAMERA_BLOCKS * 16 * 1024 - bytes);
    if (bytes > 0)
        copyToVram(image.directBitmap, vram, bytes);
}

// A Bitmap layer's changed rows into its VRAM (256 bytes a row), during VBlank; the whole
// layer cleared first when it shows another picture (or none). Rows of an even width from an
// even address go by DMA (copyToVram), others 16 bits at a time by the CPU (VRAM ignores 8-bit
// writes).
void copyBitmap(int s, int layer, const ImageLayerState &image)
{
    uint8_t *vram = reinterpret_cast<uint8_t *>(bgGetGfxPtr(imageIds[s][layer]));
    if (image.fresh)
        clearVram(vram, BITMAP_BLOCKS * 16 * 1024);
    if (!image.bitmap)
        return;
    const int w = image.bitmapWidth;
    if (w == 256)
    {
        copyToVram(image.bitmap + image.changedTop * 256, vram + image.changedTop * 256,
                   uint32_t(image.changedBottom - image.changedTop) * 256);
        return;
    }
    for (int row = image.changedTop; row < image.changedBottom; row++)
    {
        const uint8_t *from = image.bitmap + row * w;
        volatile uint16_t *to = reinterpret_cast<volatile uint16_t *>(vram + row * 256);
        if ((w & 1) == 0 && (reinterpret_cast<uintptr_t>(from) & 1) == 0)
            copyToVram(from, vram + row * 256, uint32_t(w));
        else
            for (int x = 0; x < w; x += 2)
                to[x / 2] = uint16_t(from[x] | (x + 1 < w ? from[x + 1] << 8 : 0));
    }
}

#ifdef DL_CONSOLE_DSI
// A game built for the DSi ("console": "DSi") keeps its generated data (art, sounds, maps,
// scenes) in the DSi's extra RAM, which a DS doesn't have: started on a DS (a flashcart can),
// it stops here, before any constructor touches that data (priority 101 runs before the
// others).
__attribute__((constructor(101))) static void requireDSi()
{
    if (!isDSiMode())
        core::panic(__FILE__, __LINE__, "This game needs a Nintendo DSi (or a 3DS).");
}
#endif

bool replaying() { return false; }

void init()
{
    // On a DSi in DSi mode, the ARM9 at 134 MHz instead of 67: a game sized for the DS gets
    // headroom; one built for the DSi needs it.
    if (isDSiMode())
        setCpuClock(true);

    videoSetMode(MODE_5_2D); // BG0-1 text, BG2-3 extended rotation
    videoSetModeSub(MODE_5_2D);
    // The banks as the 2D recipe has them (a scene's recipe maps them anew: setVramRecipe).
    // Its main background bank sits at offset 0 (0x06000000), where the layers' map and tile
    // bases count from.
    setVramRecipe(VramRecipe::twoD());

    // The layers as the standard plan has them (setScreenPlan lays a screen out again).
    for (Engine s : {Engine::Main, Engine::Sub})
        setScreenPlan(s, ScreenPlan::standard());
    bgExtPaletteEnable();
    bgExtPaletteEnableSub();
    irqSet(IRQ_VBLANK, vblankLines); // arms the line DMAs every frame (vblankLines)
    irqSet(IRQ_DMA3, geometrySegmentSent); // the 3D list's next segment (sendGeometry)
    irqEnable(IRQ_DMA3);

    // Windows 0 and 1 span all lines; their edges change per line (the line table), their
    // rules per frame (writeWindows). Off until a frame asks for them.
    // (One register per statement: chained assignment to volatile is deprecated in C++20.)
    for (vu16 *winv : {&REG_WIN0V, &REG_WIN1V, &REG_WIN0V_SUB, &REG_WIN1V_SUB})
        *winv = 192; // Y1 = 0, Y2 = 192

    // 1D mapping with 128-byte granularity: sprites can use all 128 KB of each bank.
    // Extended palettes on: 8bpp sprites pick one of 16 palettes of 256 colours.
    // 1D mapping in 128-byte blocks, for tiled and bitmap sprites alike (the "Bmp" mapping
    // sets both: a bitmap sprite's tile number counts the same blocks).
    oamInit(&oamMain, SpriteMapping_Bmp_1D_128, true);
    oamInit(&oamSub, SpriteMapping_Bmp_1D_128, true);
    lcdMainOnTop();
    disableSleep();   // the engine sleeps when the lid closes, between frames (os.cpp)
    consoleDebugInit(DebugDevice_NOCASH); // stderr (debug::log) to the emulator's log
#if defined(DL_LINK)
    debug_link::start(); // debug builds: the Wi-Fi link to the PC (dsi_link/debug_link.h)
#elif defined(DL_START_PROGRAMS)
    // os::startProgram reuses the loader TWiLight left in RAM: copy it before anything can
    // overwrite it (dsi_link/resident_loader.h). Started some other way, there is none to keep.
    if (!dsi_link::keepResidentLoader())
        debug::log("startProgram: no loader in RAM (not started from TWiLight Menu++)");
#endif
}

const ScreenLayout &screenLayout() { return LAYOUT; }

int micLevelNow(); // microphone.cpp
bool powerPressedNow(); // programs.cpp

void pollInput(input::RawInput &raw)
{
    raw.micLevel = micLevelNow();
    scanKeys();
    uint32_t keys = keysHeld();

    raw.buttons = keys & BUTTON_BITS;
    raw.touching = keys & KEY_TOUCH;
    raw.lidClosed = keys & KEY_LID;
    raw.powerPressed = powerPressedNow();
    if (raw.touching)
    {
        touchPosition t;
        touchRead(&t);
        raw.touchX = t.px;
        raw.touchY = t.py;
    }
}

TileHandle uploadTiles(Engine screen, const uint8_t *tiles, int width, int height, SpriteFormat format,
                       int frames)
{
    const int blocks = spriteBlocks(width, height, format), bytes = spriteBytes(width, height, format);
    const int first = allocateFrameSafe(spriteVram[int(screen)], screen, blocks * frames);
    DL_ASSERT(first >= 0, "sprite VRAM full (%s screen): can't fit %d frame%s of %dx%d (%d of %d KB in use)",
              screen == Engine::Main ? "top" : "bottom", frames, frames == 1 ? "" : "s", width, height,
              spriteVram[int(screen)].used() * SPRITE_BLOCK_BYTES / 1024,
              spriteVram[int(screen)].limit() * SPRITE_BLOCK_BYTES / 1024);
    uint8_t *vram = spriteGfxFor(screen);
    for (int f = 0; f < frames; f++)
        copyToVram(tiles + f * bytes, vram + (first + f * blocks) * SPRITE_BLOCK_BYTES, uint32_t(bytes));
    return TileHandle{first};
}

TileHandle reserveSpriteBlocks(Engine screen, int blocks)
{
    return TileHandle{allocateFrameSafe(spriteVram[int(screen)], screen, blocks)}; // -1 when there's no run
}

void writeSpriteBlocks(Engine screen, TileHandle tiles, const uint8_t *data, int bytes)
{
    uint8_t *to = spriteGfxFor(screen) + tiles.value * SPRITE_BLOCK_BYTES;
    if (spriteVram[int(screen)].isFresh(tiles.value))
        copyToVram(data, to, uint32_t(bytes));
    else
        queueVramWrite(screen, to, data, uint32_t(bytes));
}

void freeTiles(Engine screen, TileHandle tiles)
{
    FrameSafeAllocator<SPRITE_BLOCKS> &books = spriteVram[int(screen)];
    const int length = tiles.value >= 0 && tiles.value < SPRITE_BLOCKS ? books.runLength(tiles.value) : 0;
    const bool freed = books.free(tiles.value);
    DL_ASSERT(freed, "freeTiles: not an allocated block");
    const uint8_t *start = spriteGfxFor(screen) + tiles.value * SPRITE_BLOCK_BYTES;
    vramWrites[int(screen)].dropInside(start, start + length * SPRITE_BLOCK_BYTES);
}

void setSpritePalette(Engine screen, int first, const uint16_t *colors, int count)
{
    setNormalPalette(screen, 1, first, colors, count); // copied in VBlank
}

void setSpriteExtPalette(Engine screen, int palette, int first, const uint16_t *colors, int count)
{
    for (int i = 0; i < count && first + i < 256; i++)
        extPalettes[int(screen)][palette][first + i] = colors[i];
    extDirty[int(screen)] |= uint16_t(1u << palette);
}

void setBackdrop(Engine screen, uint16_t color) { setNormalPalette(screen, 0, 0, &color, 1); }

void uploadBgTiles(Engine screen, BgLayer layer, int first, const uint8_t *tiles, int count)
{
    if (!holdsText(int(screen), int(layer)))
        return; // the plan has no such layer: its VRAM is someone else's
    DL_ASSERT(first >= 0 && first + count <= BG_TILES, "uploadBgTiles: tiles %d..%d out of range", first,
              first + count - 1);
    uint8_t *vram = reinterpret_cast<uint8_t *>(bgGetGfxPtr(bgIds[int(screen)][int(layer)]));
    copyToVram(tiles, vram + first * BG_TILE_BYTES, uint32_t(count * BG_TILE_BYTES));
}

void setBgPalette(Engine screen, int palette, int first, const uint16_t *colors, int count)
{
    setNormalPalette(screen, 0, palette * 16 + first, colors, std::min(count, 16 - first));
}

int uploadImageTiles(Engine screen, const uint8_t *tiles, int count)
{
    bool released = false;
    const int first = imageVram[int(screen)].allocate(count, &released);
    if (released)
        blankForFrame(screen);
    DL_ASSERT(first >= 0, "image tiles full (%s screen): can't fit %d tiles (%d of %d in use)",
              screen == Engine::Main ? "top" : "bottom", count, imageVram[int(screen)].used(), IMAGE_TILES);
    if (tiles)
        writeImageTiles(screen, first, tiles, count);
    return first;
}

void writeImageTiles(Engine screen, int at, const uint8_t *tiles, int count)
{
    uint8_t *to = poolFor(int(screen)) + at * IMAGE_TILE_BYTES;
    if (imageVram[int(screen)].isFresh(at))
        copyToVram(tiles, to, uint32_t(count * IMAGE_TILE_BYTES));
    else
        queueVramWrite(screen, to, tiles, uint32_t(count * IMAGE_TILE_BYTES));
}

void freeImageTiles(Engine screen, int first)
{
    FrameSafeAllocator<IMAGE_TILES> &books = imageVram[int(screen)];
    const int length = first > 0 && first < IMAGE_TILES ? books.runLength(first) : 0;
    const bool freed = first > 0 && books.free(first);
    DL_ASSERT(freed, "freeImageTiles: not an allocated run");
    const uint8_t *start = poolFor(int(screen)) + first * IMAGE_TILE_BYTES;
    vramWrites[int(screen)].dropInside(start, start + length * IMAGE_TILE_BYTES);
}

void setBgExtPalette(Engine screen, int palette, int first, const uint16_t *colors, int count)
{
    for (int i = 0; i < count && first + i < 256; i++)
        bgExtPalettes[int(screen)][palette & 15][first + i] = colors[i];
    bgExtDirty[int(screen)] |= uint16_t(1u << (palette & 15));
}

uint32_t ticks() { return busTicks(); }

uint32_t ticksToMicros(uint32_t t) { return uint32_t(uint64_t(t) * 1000000u / BUS_CLOCK); }
uint32_t geometrySendTicks() { return lastSendTicks; }

void reportFrameSecond(int frames, int dropped, uint32_t meanMicros, uint32_t slowestMicros)
{
    // The 3D budget's two failures, at most one line a second (3D-17): the hardware's own flags.
    const uint16_t flags = loggedFlags;
    loggedFlags = 0;
    if (slowTests > 0) // a test list waited behind the last list's swap (up to a frame)
        debug::log("3D tests: %lu of %lu runs waited over 1 ms, slowest %lu us", (unsigned long)slowTests,
                   (unsigned long)testCalls, (unsigned long)ticksToMicros(slowestTestTicks));
    testCalls = slowTests = slowestTestTicks = 0;
    if (flags & gx_control::RAM_OVERFLOW)
        debug::log("3D: polygons dropped this second, polygon or vertex memory full (last list kept %d of 2048 "
                   "polygons, %d of 6144 vertices)", int(keptPolygons), int(keptVertices));
    if (flags & gx_control::LINE_UNDERFLOW)
        debug::log("3D: a line was drawn late this second (too much on one line); fewest lines ahead %d of 46",
                   int(bufferedLines));
#if defined(DL_LINK)
    debug_link::reportSecond(frames, dropped, meanMicros, slowestMicros, keptPolygons, keptVertices);
#else
    (void)frames, (void)dropped, (void)meanMicros, (void)slowestMicros;
#endif
}

ThreeDLoad threeDLoad()
{
    ThreeDLoad load;
    load.polygons = keptPolygons;
    load.vertices = keptVertices;
    load.bufferedLines = bufferedLines;
    load.lineUnderflow = loadFlags & gx_control::LINE_UNDERFLOW;
    load.ramOverflow = loadFlags & gx_control::RAM_OVERFLOW;
    loadFlags = 0;
    return load;
}

uint32_t vblankCount() { return vblanks; }

// The CPU writes the packed words to the FIFO itself (the list's DMA is done: geometrySending is false),
// waits until every command has run (bit 27) and the tests are done (bit 0), and reads the results.
GxTestResults runGeometryTests(const uint32_t *words, int count)
{
    GxTestResults r;
    if (!threeDOn || geometrySending || swapWaiting)
        return r;
    const uint32_t start = busTicks();
    const uint32_t statusBefore = GFX_STATUS;
    for (int i = 0; i < count; i++)
        GFX_FIFO = words[i];
    while (GFX_STATUS & (GFX_STATUS_BUSY | GFX_STATUS_TEST_BUSY))
        DL_ASSERT(busTicks() - start < BUS_CLOCK / 20,
                  "3D tests: the geometry engine still busy after 50 ms. GXSTAT before 0x%08lx, now 0x%08lx; "
                  "%d words; vblanks %d",
                  (unsigned long)statusBefore, (unsigned long)GFX_STATUS, count, int(vblanks));
    const uint32_t waited = busTicks() - start;
    testCalls = testCalls + 1;
    if (waited > slowestTestTicks)
        slowestTestTicks = waited;
    if (waited > BUS_CLOCK / 1000)
        slowTests = slowTests + 1;
    r.ran = true;
    r.boxInside = GFX_STATUS & GFX_STATUS_TEST_INSIDE;
    for (int i = 0; i < 4; i++)
        r.position[i] = GFX_POS_RESULT[i];
    for (int i = 0; i < 3; i++)
        r.vector[i] = GFX_VEC_RESULT[i];
    return r;
}

int frameTimePercent()
{
    // Each frame's work starts just after VBlank begins (line 192).
    int lines = (REG_VCOUNT - VBLANK_START + LINES_PER_FRAME) % LINES_PER_FRAME;
    return lines * 100 / LINES_PER_FRAME;
}

namespace {
bool echoOn = false;
int spriteLimit(int s) { return vram.engines[s].spriteBytes / SPRITE_BLOCK_BYTES; }
} // namespace

// The VRAM recipe: the nine banks mapped anew; both engines' sprite memory emptied and sized
// as the recipe gives it; every extended palette copied into its new bank at the next present.
void writeEcho(int echo); // below

void setVramRecipe(const VramRecipe &next)
{
    // The echo borrows a bank. A recipe change comes with a scene change whose old scene's effects are
    // already reset, but the echo itself would end only at the next present: end it now.
    if (echoOn)
        writeEcho(0);
    char why[160];
    DL_ASSERT(!recipeProblem(next, why, int(sizeof why)), "VRAM recipe: %s", why);
    recipe = next;
    vram = assignVram(next);
    captures = CaptureBanks{}; // (the VBlank interrupt reads it: off while the banks move)
    for (int b = 0; b < VRAM_BANK_COUNT; b++)
        setBank(b, bankControl(b, recipe.banks[b]));
    if (vram.capture.mainBank >= 0) // the pictures start empty (transparent)
    {
        for (int b : {int(vram.capture.mainBank), int(vram.capture.subBank), int(vram.capture.viewportBank),
                      int(vram.capture.multipassBank)})
            if (b >= 0)
            {
                clearVram(const_cast<uint16_t *>(lendBank(b)), b == vram.capture.viewportBank ? 128 * 1024 : 256 * 192 * 2);
                returnBank(b);
            }
        queuedCount = 0;
        shownPicture = uint8_t(Engine::Main);
        captureIntoMainBank = false;
        captures = vram.capture;
    }
    for (int s = 0; s < ENGINE_COUNT; s++)
    {
        spriteVram[s] = FrameSafeAllocator<SPRITE_BLOCKS>{};
        vramWrites[s].clear(); // the sprites' owners upload again
        spriteVram[s].setLimit(spriteLimit(s));
        extDirty[s] = bgExtDirty[s] = 0xFFFF;
    }
}

// The echo (ScreenEffects::echo): display capture blends the main engine's picture with the
// last capture into the recipe's capture bank (the 2D recipe's: A, the main sprites' bank; the
// 3DEcho recipe's spare D), and the screen shows that bank (display mode 2). In the 2D recipe
// turning it on lends the bank: the main sprites move to the stand-in bank (E, 64 KB; what is
// uploaded below 64 KB is copied over), and back when it turns off. Called in VBlank.
void writeEcho(int echo)
{
    const EchoLoan loan = vram.echo;
    if ((echo > 0) != echoOn)
    {
        echoOn = echo > 0;
        DL_ASSERT(loan.possible(), "echo: the VRAM recipe has no bank to spare for it (the 2D and 3DEcho recipes have)");
        volatile uint16_t *captured = reinterpret_cast<volatile uint16_t *>(bankCpuAddress(loan.captureBank));
        if (loan.standInBank < 0) // a spare bank, the CPU's already: nothing to lend
        {
            if (echoOn)
                for (int i = 0; i < 256 * 192; i++) // no old picture to blend with yet
                    captured[i] = 0;
            else
                REG_DISPCAPCNT = 0;
            REG_DISPCNT = (REG_DISPCNT & ~(0xFu << 16)) | // display mode 2 (VRAM: the capture bank) or 1
                          (echoOn ? (2u << 16) | (unsigned(loan.captureBank) << 18) : (1u << 16));
        }
        else
        {
            const int half = spriteLimit(0) / 2;
            volatile uint16_t *standIn = reinterpret_cast<volatile uint16_t *>(bankCpuAddress(loan.standInBank));
            const BankSetting sprites{BankUse::MainSprites, 0};
            waitForGeometryDma(); // the copies below take channel 3
            if (echoOn)
            {
                const bool fits = spriteVram[0].setLimit(half);
                DL_ASSERT(fits, "echo: the main engine's sprites use more than %d KB of VRAM (the echo lends half of it)",
                          half * SPRITE_BLOCK_BYTES / 1024);
                setBank(loan.standInBank, BANK_CONTROL_CPU);
                setBank(loan.captureBank, BANK_CONTROL_CPU);
                dmaCopyWords(3, (const void *)captured, (void *)standIn, uint32_t(half * SPRITE_BLOCK_BYTES)); // the sprites
                setBank(loan.standInBank, bankControl(loan.standInBank, sprites));
                for (int i = 0; i < 256 * 192; i++) // no old picture to blend with yet
                    captured[i] = 0;
                REG_DISPCNT = (REG_DISPCNT & ~(0xFu << 16)) | (2u << 16) | // display mode 2: VRAM, the capture bank
                              (unsigned(loan.captureBank) << 18);
            }
            else
            {
                REG_DISPCAPCNT = 0;
                REG_DISPCNT = (REG_DISPCNT & ~(0xFu << 16)) | (1u << 16); // display mode 1: the engine's picture
                setBank(loan.standInBank, BANK_CONTROL_CPU);
                dmaCopyWords(3, (const void *)standIn, (void *)captured, uint32_t(half * SPRITE_BLOCK_BYTES));
                returnBank(loan.captureBank);
                returnBank(loan.standInBank);
                spriteVram[0].setLimit(spriteLimit(0));
            }
        }
    }
    if (echoOn) // capture this frame: (picture * (16 - echo) + capture bank * echo) / 16, back into it
        REG_DISPCAPCNT = DCAP_ENABLE | DCAP_MODE(DCAP_MODE_BLEND) | DCAP_SRC_A(DCAP_SRC_A_COMPOSITED) |
                         DCAP_SRC_B(0) | DCAP_SIZE(3) | DCAP_BANK(unsigned(loan.captureBank)) | DCAP_OFFSET(0) |
                         DCAP_SRC_ADDR(0) | DCAP_A(16 - echo) | DCAP_B(echo);
}

void (*waitForVBlank)() = swiWaitForVBlank; // vblank_wait.h

void presentIdle()
{
#if defined(DL_LINK)
    debug_link::beforeVBlank();
    debug_link::waitForVBlank();
#else
    waitForVBlank();
#endif
}

bool needsEveryFrame() { return captures.mainBank >= 0 || listLeftOut; }

void present(const DisplayState &state)
{
    // 1. Write the RAM copies of OAM (safe at any time).
    for (Engine screen : {Engine::Main, Engine::Sub})
    {
        OamState *oam = oamFor(screen);
        const ScreenState &s = state[screen];

        for (int i = 0; i < s.matrixCount; i++)
        {
            const AffineMatrix &m = s.matrices[i];
            // libnds' argument order is (hdx, hdy, vdx, vdy) = (pa, pc, pb, pd).
            oamAffineTransformation(oam, i, m.pa, m.pc, m.pb, m.pd);
        }

        const bool allMosaic = mosaicSizes(s.effects).allSprites;
        for (int i = 0; i < s.spriteCount; i++)
        {
            const OamEntry &e = s.sprites[i];
            // OAM stores x in 9 bits and y in 8 bits; negative values wrap,
            // which is how the hardware shows sprites partly off the top/left.
            const bool bitmap = e.format == SpriteFormat::Bitmap;
            // A bitmap sprite's palette field is its alpha (1..15).
            oamSet(oam, i, e.x & 0x1FF, e.y & 0xFF, e.priority, bitmap ? std::clamp(int(e.alpha), 1, 15) : e.palette,
                   spriteSize(e.width, e.height),
                   bitmap                            ? SpriteColorFormat_Bmp
                   : e.format == SpriteFormat::Bpp4 ? SpriteColorFormat_16Color
                                                    : SpriteColorFormat_256Color,
                   spriteGfxFor(screen) + e.tiles.value * SPRITE_BLOCK_BYTES, e.matrix, e.doubleSize, false,
                   false, false, e.mosaic || allMosaic); // the MOSAIC register's size (writeEffects)
            if (!bitmap) // a bitmap sprite's mode is "bitmap" (oamSet wrote it)
                oamSetBlendMode(oam, i,
                                e.window ? SpriteMode_Windowed : e.translucent ? SpriteMode_Blended : SpriteMode_Normal);
        }

        // Hide the rest. (Careful: oamClear's count 0 means "all", not "none".)
        if (s.spriteCount < MAX_SPRITES)
            oamClear(oam, s.spriteCount, MAX_SPRITES - s.spriteCount);
    }

    // 2. Which background maps changed? Keep the new ones as the copy source.
    bool changed[ENGINE_COUNT][BG_LAYERS];
    for (int s = 0; s < ENGINE_COUNT; s++)
        for (int layer = 0; layer < BG_LAYERS; layer++)
        {
            const BgMap &map = state.screens[s].bg[layer];
            changed[s][layer] = !sameMap(map, shownMaps[s][layer]);
            if (changed[s][layer])
                shownMaps[s][layer] = map;
        }
    bool imageChanged[ENGINE_COUNT][IMAGE_LAYERS];
    ImageMapCopy imageCopies[ENGINE_COUNT][IMAGE_LAYERS]; // of an Image layer's map, from what VRAM holds
    for (int s = 0; s < ENGINE_COUNT; s++)
        for (int layer = 0; layer < IMAGE_LAYERS; layer++)
        {
            const ImageLayerState &image = state.screens[s].images[layer];
            static bool wrapping[ENGINE_COUNT][IMAGE_LAYERS];
            if (image.wrap != wrapping[s][layer]) // BGxCNT bit 13 (a PerspectiveEffect's repeat)
            {
                wrapping[s][layer] = image.wrap;
                image.wrap ? bgWrapOn(imageIds[s][layer]) : bgWrapOff(imageIds[s][layer]);
            }
            if (layer == 0) // the text layer follows a slide (the renderer moved the rest)
                bgSetScroll(bgIds[s][int(BgLayer::Labels)], -state.screens[s].effects.slideX,
                            -state.screens[s].effects.slideY);
            imageChanged[s][layer] = image.version != shownImageVersions[s][layer];
            if (!imageChanged[s][layer])
                continue;
            imageCopies[s][layer] = imageMapCopy(image, shownImageVersions[s][layer]);
            shownImageVersions[s][layer] = image.version;
        }

    // The line tables, staged while the screen is still drawing, into the set the DMAs aren't
    // reading; handed over for the next VBlank's interrupt to arm (vblankLines).
    const int set = armedSet ^ 1;
    for (Engine screen : {Engine::Main, Engine::Sub})
        prepareLines(set, screen, state[screen]);
    publishedSet = set;

    // The 3D command list, sent while the CPU waits for VBlank; the swap at VBlank shows its
    // picture with the 2D state copied below.
    const ThreeDState &threeD = state.threeD;
    if (threeDOn && threeD.geometry && threeD.geometry->finished())
    {
        // With a capture each frame, captureFrame (the VBlank interrupt) learns whose picture is on its way: the
        // queue and the send's start in one step, so the interrupt never sees one without the other.
        waitForGeometryDma(); // (nothing to wait for; never with the interrupts off)
        // (Not with captures: their pictures come in turn, and each is shown for a set number of frames.)
        const uint32_t passed = busTicks() - lastVBlankTicks;
        listLeftOut = captures.mainBank < 0 &&
                      lateSwap.leaveOut(swapWaiting, lastEngineTicks, passed < FRAME_TICKS ? FRAME_TICKS - passed : 0,
                                        BUS_CLOCK / 1000);
    }
    if (threeDOn && threeD.geometry && threeD.geometry->finished() && !listLeftOut)
    {
        const uint32_t ime = REG_IME;
        REG_IME = 0;
        if (captures.mainBank >= 0)
            queuePicture(threeD.half == ScreenHalf::Left    ? LEFT_HALF_PICTURE
                         : threeD.half == ScreenHalf::Right ? RIGHT_HALF_PICTURE
                         : threeD.viewport >= 0             ? uint8_t(VIEWPORT_PICTURE + threeD.viewport)
                                                            : uint8_t(threeD.picture));
        sendGeometry(*threeD.geometry);
        REG_IME = ime;
    }

    // 3. Wait for VBlank (its interrupt has armed the line DMAs), then copy to the hardware
    // while nothing is being drawn: first the registers, then the copies (OAM, palettes,
    // tiles), which may take most of VBlank. Debug builds do the link's work first, and wait
    // in a way that lets the Wi-Fi thread run (dsi_link/debug_link.h).
#if defined(DL_LINK)
    debug_link::beforeVBlank();
    debug_link::waitForVBlank();
#else
    waitForVBlank();
#endif
    static bool mainOnBottom = false;
    if (state.mainOnBottom != mainOnBottom) // the engines trade screens: one register bit
    {
        mainOnBottom = state.mainOnBottom;
        if (mainOnBottom)
            lcdMainOnBottom();
        else
            lcdMainOnTop();
    }
    if (threeDOn) // the rendering engine's registers, for the picture swapped in at this VBlank
    {
        // The last frame's load: the flags are kept until written back as 1s (acknowledged).
        const uint16_t flags = GFX_CONTROL & (gx_control::LINE_UNDERFLOW | gx_control::RAM_OVERFLOW);
        loadFlags |= flags;
        loggedFlags |= flags;
        bufferedLines = uint8_t(GFX_RDLINES_COUNT & 63);
        GFX_CONTROL = threeD.control | flags;
        GFX_CLEAR_COLOR = threeD.clearColor;
        GFX_CLEAR_DEPTH = threeD.clearDepth;
        GFX_CLRIMAGE_OFFSET = threeD.rearPlaneOffset; // the rear plane bitmap's scroll
        GFX_ALPHA_TEST = threeD.alphaTestReference & 31;
        bgSetPriority(bgIds[int(Engine::Main)][0], threeD.priority & 3); // where sprites drawn as quads put it
        for (int i = 0; i < 32; i++) // 32 halfwords (never 8-bit writes)
            GFX_TOON_TABLE[i] = threeD.toonTable[i];
        GFX_FOG_COLOR = threeD.fogColor;
        GFX_FOG_OFFSET = threeD.fogOffset & 0x7FFF;
        // The table as 8 words (I/O registers take 32-bit writes; never 8-bit ones to be safe).
        volatile uint32_t *fogTable = reinterpret_cast<volatile uint32_t *>(GFX_FOG_TABLE);
        for (int i = 0; i < 8; i++)
            fogTable[i] = uint32_t(threeD.fogTable[4 * i] & 127) | uint32_t(threeD.fogTable[4 * i + 1] & 127) << 8 |
                          uint32_t(threeD.fogTable[4 * i + 2] & 127) << 16 |
                          uint32_t(threeD.fogTable[4 * i + 3] & 127) << 24;
        for (int i = 0; i < 8; i++)
            GFX_EDGE_TABLE[i] = threeD.edgeColors[i];
    }
    bgUpdate(); // the text layers' scroll; then line 0's registers over it (below)
    for (Engine screen : {Engine::Main, Engine::Sub})
    {
        writeEffects(screen, state[screen].effects);
        writeWindows(screen, state[screen].windows);
        writeLine0(screen, staged[armedSet][int(screen)]); // what bgUpdate and the effects wrote over
    }
    copySpriteTable(oamMain, OAM);
    copySpriteTable(oamSub, OAM_SUB);
    copyNormalPalettes();
    if (const int bs = backdropScreen; bs >= 0) // the palette copy rewrote entry 0: line 0's backdrop again
        bgPaletteFor(Engine(bs))[0] = staged[armedSet][bs].backdrop[0];
    copyExtPalettes();
    copyBgExtPalettes();
    writeEcho(state[Engine::Main].effects.echo);
    for (int s = 0; s < ENGINE_COUNT; s++)
        for (int layer = 0; layer < IMAGE_LAYERS; layer++)
            if (imageChanged[s][layer] && hasRole(s, 2 + layer, LayerRole::Bitmap))
                copyBitmap(s, layer, state.screens[s].images[layer]);
            else if (imageChanged[s][layer] && hasRole(s, 2 + layer, LayerRole::Camera))
                copyCameraPicture(s, layer, state.screens[s].images[layer]);
            else if (imageChanged[s][layer] && hasRole(s, 2 + layer, LayerRole::Image))
            {
                copyImageMap(state.screens[s][ImageLayer(layer)], imageCopies[s][layer],
                             bgGetMapPtr(imageIds[s][layer]));
            }
    for (int s = 0; s < ENGINE_COUNT; s++)
    {
        // Label strips drawn this frame first, then the maps that point at them.
        const BgTileUpload &u = state.screens[s].labelTiles;
        if (u.count > 0)
            uploadBgTiles(Engine(s), BgLayer::Labels, u.first, u.source, u.count);
        for (int layer = 0; layer < BG_LAYERS; layer++)
            if (changed[s][layer] && holdsText(s, layer)) // the visible 24 rows of the map
                copyToVram(&shownMaps[s][layer], bgGetMapPtr(bgIds[s][layer]), sizeof(BgMap));
    }
    // G11: the rewrites of shown runs, now that nothing is drawn; then what the frame freed is
    // free (the OAM and maps just copied no longer point there) and what it allocated is shown.
    uint32_t budget = VBLANK_WRITE_BYTES;
    for (int s = 0; s < ENGINE_COUNT; s++)
    {
        if (vramWrites[s].count() > 0 && budget > 0)
            budget -= std::min(budget, vramWrites[s].copyWithin(budget, [](uint8_t *to, const uint8_t *from, uint32_t n) {
                copyToVram(from, to, n);
            }));
        if (vramWrites[s].count() > 0)
            debug::log("VRAM: %d art change%s on the %s screen past this VBlank's budget: shown a frame late",
                       vramWrites[s].count(), vramWrites[s].count() == 1 ? "" : "s", s == 0 ? "top" : "bottom");
        spriteVram[s].presented();
        imageVram[s].presented();
    }
    // The 3D list sent (normally long since): the next frame builds its own in the same words.
    waitForGeometryDma();
}

void writeTextureMemory(int32_t offset, const void *data, int32_t bytes)
{
    writeThreeDMemory(BankUse::Textures, offset, static_cast<const uint8_t *>(data), bytes);
}

void writeTexturePalette(int32_t offset, const uint16_t *colors, int count)
{
    writeThreeDMemory(BankUse::TexturePalettes, offset, reinterpret_cast<const uint8_t *>(colors), count * 2);
}

} // namespace platform
