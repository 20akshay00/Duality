// DS implementation of the platform interface.

#include "duality/platform/platform.h"

#include "duality/core/assert.h"
#include "duality/core/memory/block_allocator.h"

#include <initializer_list>
#include <nds.h>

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
constexpr int VBLANK_START = 192;
constexpr uint32_t BUTTON_BITS = 0x0FFF; // KEY_A ... KEY_Y

const ScreenLayout LAYOUT{}; // 256x192 screens, 64 px gap (see display_state.h)

OamState *oamFor(Engine screen) { return screen == Engine::Main ? &oamMain : &oamSub; }
uint16_t *spritePaletteFor(Engine screen) { return screen == Engine::Main ? SPRITE_PALETTE : SPRITE_PALETTE_SUB; }
uint16_t *bgPaletteFor(Engine screen) { return screen == Engine::Main ? BG_PALETTE : BG_PALETTE_SUB; }

// Background VRAM, per screen (bank B on the top screen, C on the bottom):
//   0 KB    BG0's map (2 KB),  2 KB  BG1's map (2 KB)    map bases 0 and 1 (2 KB units)
//   16 KB   BG0's tiles (debug font, 3 KB)                tile base 1 (16 KB units)
//   32 KB   BG1's tiles (labels, up to 1024 x 32 B)       tile base 2
//   4 KB    BG2's map, 8 KB BG3's map (4 KB each: 64x32)  map bases 2 and 4
//   64 KB   image tiles, shared by BG2 and BG3            tile base 4
//           (1024 x 64 B, to the end of the bank)
constexpr int MAP_BASE[BG_LAYERS] = {0, 1};
constexpr int TILE_BASE[BG_LAYERS] = {1, 2};
constexpr int IMAGE_MAP_BASE[IMAGE_LAYERS] = {2, 4};
constexpr int IMAGE_TILE_BASE = 4;

int bgIds[ENGINE_COUNT][BG_LAYERS]; // libnds background ids (bgInit / bgInitSub)
int imageIds[ENGINE_COUNT][IMAGE_LAYERS];

// What each map in VRAM holds now, so present() copies only maps that changed.
BgMap shownMaps[ENGINE_COUNT][BG_LAYERS];
uint32_t shownImageVersions[ENGINE_COUNT][IMAGE_LAYERS]; // 0: the blank maps of init()

// An image layer's map is 64x32 cells: two 32x32 blocks side by side (the
// hardware's layout for 512x256). The window's 33 columns are columns 0-31 of
// the left block and column 0 of the right one; this is it in that layout.
uint16_t imageBlocks[ENGINE_COUNT][IMAGE_LAYERS][2][IMAGE_ROWS][32];

// The image tile pool of each screen, in tiles. Tile 0 stays blank.
BlockAllocator<IMAGE_TILES> imageVram[ENGINE_COUNT];

// Extended background palettes, kept like the sprite ones: in RAM, copied during
// VBlank. Each image palette goes into the slots of both BG2 and BG3 (slots 2
// and 3), so an image may be on either layer. Bank G holds the top screen's slots
// 2-3; bank H the bottom screen's slots 0-3.
uint16_t bgExtPalettes[ENGINE_COUNT][16][256];
uint16_t bgExtDirty[ENGINE_COUNT] = {0xFFFF, 0xFFFF};

void copyBgExtPalettes()
{
    for (int s = 0; s < ENGINE_COUNT; s++)
    {
        if (!bgExtDirty[s])
            continue;
        volatile uint16_t *slot2;
        if (s == 0)
        {
            vramSetBankG(VRAM_G_LCD);
            slot2 = VRAM_G; // bank G holds slots 2 and 3
        }
        else
        {
            vramSetBankH(VRAM_H_LCD);
            slot2 = VRAM_H + 2 * 4096; // bank H holds slots 0-3, 8 KB (4096 entries) each
        }
        for (int p = 0; p < 16; p++)
            if (bgExtDirty[s] & (1u << p))
                for (int i = 0; i < 256; i++)
                {
                    slot2[p * 256 + i] = bgExtPalettes[s][p][i];        // BG2
                    slot2[4096 + p * 256 + i] = bgExtPalettes[s][p][i]; // BG3
                }
        if (s == 0)
            vramSetBankG(VRAM_G_BG_EXT_PALETTE_SLOT23);
        else
            vramSetBankH(VRAM_H_SUB_BG_EXT_PALETTE);
        bgExtDirty[s] = 0;
    }
}

// Sprite VRAM (bank A on the top screen, D on the bottom), in 128-byte blocks.
// The engine allocates it itself (not libnds' oamAllocateGfx) so that all frames
// of a texture sit in one run.
BlockAllocator<SPRITE_BLOCKS> spriteVram[ENGINE_COUNT];
uint8_t *spriteGfxFor(Engine screen)
{
    return reinterpret_cast<uint8_t *>(screen == Engine::Main ? SPRITE_GFX : SPRITE_GFX_SUB);
}

// Extended sprite palettes (16 x 256 colours per screen: bank F on the top screen,
// I on the bottom). While a bank is mapped as palette memory the CPU can't reach
// it, so changes are kept here and copied during VBlank (present), with the bank
// mapped to the CPU for a moment.
uint16_t extPalettes[ENGINE_COUNT][16][256];
uint16_t extDirty[ENGINE_COUNT] = {0xFFFF, 0xFFFF}; // one bit per palette; all at start (VRAM isn't cleared)

// During VBlank: changed extended palettes into banks F / I, each mapped to the
// CPU (LCD mode) for the copy and back to palette memory after.
void copyExtPalettes()
{
    for (int s = 0; s < ENGINE_COUNT; s++)
    {
        if (!extDirty[s])
            continue;
        if (s == 0)
            vramSetBankF(VRAM_F_LCD);
        else
            vramSetBankI(VRAM_I_LCD);
        volatile uint16_t *bank = s == 0 ? VRAM_F : VRAM_I;
        for (int p = 0; p < 16; p++)
            if (extDirty[s] & (1u << p))
                for (int i = 0; i < 256; i++) // 16-bit CPU writes: VRAM ignores 8-bit ones; no cache issue
                    bank[p * 256 + i] = extPalettes[s][p][i];
        if (s == 0)
            vramSetBankF(VRAM_F_SPRITE_EXT_PALETTE);
        else
            vramSetBankI(VRAM_I_SUB_SPRITE_EXT_PALETTE);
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

// The one way the engine copies CPU-written data into VRAM. DMA reads RAM
// directly and doesn't see the ARM9 data cache, so the source must be flushed
// first or real hardware copies stale bytes. (melonDS doesn't emulate the
// cache, so skipping this would look fine in the emulator.)
// DMA can't read the TCMs either, and the stack is in DTCM: data built in a local
// buffer (the Keyboard's tiles) is copied by the CPU instead, 16 bits at a time
// (VRAM ignores 8-bit writes; the source may be unaligned).
void copyToVram(const void *source, void *vram, uint32_t bytes)
{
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

// fx_target bits are BLDCNT's first-target bits, which libnds names BLEND_SRC_*.
static_assert(fx_target::BG0 == BLEND_SRC_BG0 && fx_target::BG3 == BLEND_SRC_BG3);
static_assert(fx_target::OBJ == BLEND_SRC_SPRITE && fx_target::BACKDROP == BLEND_SRC_BACKDROP);

// A window mask's DMA channels, one per engine (libnds' dmaCopy uses channel 3).
constexpr uint8_t MASK_DMA[ENGINE_COUNT] = {0, 1};

// WIN0H, with WIN1H after it: one 32-bit write sets both (a WindowMask line).
volatile uint32_t *windowEdges(Engine screen)
{
    return reinterpret_cast<volatile uint32_t *>(screen == Engine::Main ? &REG_WIN0H : &REG_WIN0H_SUB);
}

// A window mask (iris, wipe): windows 0 and 1 hold its spans, changed every line. Line 0's
// edges are written now (VBlank); an HBlank DMA writes each next line's at the end
// of the line before, from the table, one word at a time into the same registers.
// It is stopped and armed again every frame, so its source starts at line 1 again.
// Not stated by GBATEK for the DS: that a write in HBlank takes effect on the next
// line (as on the GBA); docs/transitions.html, section 5.
void writeMask(Engine screen, const WindowMask *mask)
{
    const bool top = screen == Engine::Main;
    const WINDOW both = WINDOW(WINDOW_0 | WINDOW_1);
    dmaStopSafe(MASK_DMA[int(screen)]);
    if (!mask)
    {
        top ? windowDisable(both) : windowDisableSub(both);
        return;
    }
    DC_FlushRange(mask->lines, sizeof mask->lines); // written by the CPU: DMA reads RAM, not the cache
    *windowEdges(screen) = mask->lines[0];
    dmaSetParams(MASK_DMA[int(screen)], &mask->lines[1], const_cast<uint32_t *>(windowEdges(screen)),
                 DMA_ENABLE | DMA_REPEAT | DMA_START_HBL | DMA_32_BIT | DMA_SRC_INC | DMA_DST_RESET | 1);
    top ? windowEnable(both) : windowEnableSub(both);
}

// Engine effects (display_state.h, ScreenEffects) into one engine's registers, with
// libnds' functions where it has them. Called during VBlank. Mosaic is enabled once
// on BG1-3 and every sprite (init, present); the block size alone switches it.
void writeEffects(Engine screen, const ScreenEffects &e)
{
    const bool top = screen == Engine::Main;
    setBrightness(top ? 1 : 2, e.brightness); // 1: the main engine (the top screen), 2: the sub engine

    // One mode per engine: brighten / darken (targets), else alpha blending (the translucent
    // layers). The second targets, what a translucent pixel blends with, are always set: a
    // translucent sprite blends in any mode. The debug text (BG0) takes no part.
    const int mode = e.effect == ColorEffect::Brighten ? BLEND_FADE_WHITE
                     : e.effect == ColorEffect::Darken ? BLEND_FADE_BLACK
                     : e.alphaTargets                  ? BLEND_ALPHA
                                                       : BLEND_NONE;
    const uint16_t first = mode == BLEND_ALPHA ? e.alphaTargets : mode == BLEND_NONE ? 0 : e.targets;
    constexpr uint16_t SECOND = uint16_t((fx_target::BG1 | fx_target::BG2 | fx_target::BG3 | fx_target::OBJ |
                                          fx_target::BACKDROP) << 8);
    (top ? REG_BLDCNT : REG_BLDCNT_SUB) = uint16_t(mode | (first & 0x3F) | SECOND); // (no libnds function)
    (top ? REG_BLDY : REG_BLDY_SUB) = BLDY_EVY(e.level);
    const int eva = e.alpha > 16 ? 16 : e.alpha;
    (top ? REG_BLDALPHA : REG_BLDALPHA_SUB) = uint16_t(eva | (16 - eva) << 8); // EVA, EVB
    // Outside the windows: effects off, except under a mask that only hides (a slide).
    vu16 &winout = top ? REG_WINOUT : REG_WINOUT_SUB;
    winout = uint16_t(e.mask && e.maskKeepsEffects ? winout | BIT(5) : winout & ~BIT(5));

    const unsigned m = (e.mosaic > 0 ? e.mosaic : 1) - 1u; // libnds takes size - 1, 0..15
    if (top)
    {
        bgSetMosaic(m, m);
        oamSetMosaic(m, m);
    }
    else
    {
        bgSetMosaicSub(m, m);
        oamSetMosaicSub(m, m);
    }
    writeMask(screen, e.mask);
}

// VRAM ignores 8-bit writes, and memset may use them: clear 16 bits at a time.
void clearVram(void *vram, int bytes)
{
    volatile uint16_t *p = static_cast<volatile uint16_t *>(vram);
    for (int i = 0; i < bytes / 2; i++)
        p[i] = 0;
}

} // namespace

void init()
{
    videoSetMode(MODE_0_2D);
    videoSetModeSub(MODE_0_2D);
    vramSetBankA(VRAM_A_MAIN_SPRITE); // 128 KB of sprite graphics for the top screen
    // 128 KB of background graphics for the top screen. Explicitly at 0x06000000, where
    // the layers' map and tile bases count from: plain VRAM_B_MAIN_BG means the second
    // slot, 0x06020000 (bank A usually takes the first), leaving the layers unbacked.
    vramSetBankB(VRAM_B_MAIN_BG_0x06000000);
    vramSetBankC(VRAM_C_SUB_BG);      // ... and for the bottom screen
    vramSetBankD(VRAM_D_SUB_SPRITE);  // 128 KB of sprite graphics for the bottom screen
    vramSetBankF(VRAM_F_SPRITE_EXT_PALETTE);     // extended sprite palettes, top screen
    vramSetBankI(VRAM_I_SUB_SPRITE_EXT_PALETTE); // ... and bottom screen
    vramSetBankG(VRAM_G_BG_EXT_PALETTE_SLOT23);  // extended background palettes of BG2/BG3, top
    vramSetBankH(VRAM_H_SUB_BG_EXT_PALETTE);     // ... and bottom (slots 0-3; 2 and 3 used)

    // Two tiled 4bpp layers per screen (BG0 debug text, BG1 labels), maps 256x256 pixels.
    for (int layer = 0; layer < BG_LAYERS; layer++)
    {
        bgIds[0][layer] = bgInit(layer, BgType_Text4bpp, BgSize_T_256x256, MAP_BASE[layer], TILE_BASE[layer]);
        bgIds[1][layer] = bgInitSub(layer, BgType_Text4bpp, BgSize_T_256x256, MAP_BASE[layer], TILE_BASE[layer]);
        for (int s = 0; s < ENGINE_COUNT; s++)
        {
            bgSetPriority(bgIds[s][layer], BG_PRIORITY[layer]);
            if (layer == int(BgLayer::Labels))
                bgMosaicEnable(bgIds[s][layer]); // the debug text (BG0) never pixelates
            // VRAM isn't cleared at power-on: start with an empty map (all 32x32 entries)
            // and a blank tile 0, the tile every empty cell shows.
            clearVram(bgGetMapPtr(bgIds[s][layer]), 32 * 32 * 2);
            clearVram(bgGetGfxPtr(bgIds[s][layer]), BG_TILE_BYTES);
        }
    }

    // Two 8bpp image layers per screen (BG2 front, BG3 back), maps 512x256 pixels
    // (64x32 cells, the room the scrolled window needs), one shared tile pool.
    // Extended palettes on: 8bpp layers take colours from their slot's 16 palettes.
    for (int layer = 0; layer < IMAGE_LAYERS; layer++)
    {
        imageIds[0][layer] =
            bgInit(2 + layer, BgType_Text8bpp, BgSize_T_512x256, IMAGE_MAP_BASE[layer], IMAGE_TILE_BASE);
        imageIds[1][layer] =
            bgInitSub(2 + layer, BgType_Text8bpp, BgSize_T_512x256, IMAGE_MAP_BASE[layer], IMAGE_TILE_BASE);
        for (int s = 0; s < ENGINE_COUNT; s++)
        {
            bgSetPriority(imageIds[s][layer], IMAGE_PRIORITY[layer]);
            bgMosaicEnable(imageIds[s][layer]);
            clearVram(bgGetMapPtr(imageIds[s][layer]), 64 * 32 * 2);
        }
    }
    for (int s = 0; s < ENGINE_COUNT; s++)
    {
        imageVram[s].allocate(1); // tile 0: the blank tile of empty cells
        clearVram(bgGetGfxPtr(imageIds[s][0]), IMAGE_TILE_BYTES);
    }
    bgExtPaletteEnable();
    bgExtPaletteEnableSub();

    // Windows 0 and 1 are a mask's spans (writeMask), enabled only while there is
    // one: inside them no layer shows and the colour effect applies (the backdrop
    // darkened or brightened); outside them every layer shows, without the effect.
    // Both span all lines; their edges change per line.
    // (One register per statement: chained assignment to volatile is deprecated in C++20.)
    for (vu16 *winin : {&REG_WININ, &REG_WININ_SUB})
        *winin = BIT(5) | BIT(13); // the effect bits of windows 0 and 1 (no libnds function)
    for (vu16 *winv : {&REG_WIN0V, &REG_WIN1V, &REG_WIN0V_SUB, &REG_WIN1V_SUB})
        *winv = 192; // Y1 = 0, Y2 = 192
    for (int s = 0; s < ENGINE_COUNT; s++)
    {
        for (int layer = 0; layer < BG_LAYERS; layer++)
            bgWindowEnable(bgIds[s][layer], WINDOW_OUT);
        for (int layer = 0; layer < IMAGE_LAYERS; layer++)
            bgWindowEnable(imageIds[s][layer], WINDOW_OUT);
    }

    // 1D mapping with 128-byte granularity: sprites can use all 128 KB of each bank.
    // Extended palettes on: 8bpp sprites pick one of 16 palettes of 256 colours.
    oamInit(&oamMain, SpriteMapping_1D_128, true);
    oamInit(&oamSub, SpriteMapping_1D_128, true);
    oamWindowEnable(&oamMain, WINDOW_OUT); // sprites outside a mask (see the windows above)
    oamWindowEnable(&oamSub, WINDOW_OUT);
    lcdMainOnTop();
    cpuStartTiming(2); // timers 2 and 3, cascaded into a 32-bit counter (platform::ticks)
    disableSleep();    // the engine sleeps when the lid closes, between frames (os.cpp)
    consoleDebugInit(DebugDevice_NOCASH); // stderr (debug::log) to the emulator's log
}

const ScreenLayout &screenLayout() { return LAYOUT; }

void pollInput(input::RawInput &raw)
{
    scanKeys();
    uint32_t keys = keysHeld();

    raw.buttons = keys & BUTTON_BITS;
    raw.touching = keys & KEY_TOUCH;
    raw.lidClosed = keys & KEY_LID;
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
    const int first = spriteVram[int(screen)].allocate(blocks * frames);
    DL_ASSERT(first >= 0, "sprite VRAM full (%s screen): can't fit %d frame%s of %dx%d (%d of %d KB in use)",
              screen == Engine::Main ? "top" : "bottom", frames, frames == 1 ? "" : "s", width, height,
              spriteVram[int(screen)].used() * SPRITE_BLOCK_BYTES / 1024, SPRITE_VRAM_BYTES / 1024);
    uint8_t *vram = spriteGfxFor(screen);
    for (int f = 0; f < frames; f++)
        copyToVram(tiles + f * bytes, vram + (first + f * blocks) * SPRITE_BLOCK_BYTES, uint32_t(bytes));
    return TileHandle{first};
}

void freeTiles(Engine screen, TileHandle tiles)
{
    const bool freed = spriteVram[int(screen)].free(tiles.value);
    DL_ASSERT(freed, "freeTiles: not an allocated block");
}

void setSpritePalette(Engine screen, int first, const uint16_t *colors, int count)
{
    uint16_t *palette = spritePaletteFor(screen);
    for (int i = 0; i < count; i++) // 16-bit CPU writes: no DMA, no cache issue
        palette[first + i] = colors[i];
}

void setSpriteExtPalette(Engine screen, int palette, int first, const uint16_t *colors, int count)
{
    for (int i = 0; i < count && first + i < 256; i++)
        extPalettes[int(screen)][palette][first + i] = colors[i];
    extDirty[int(screen)] |= uint16_t(1u << palette);
}

void setBackdrop(Engine screen, uint16_t color) { bgPaletteFor(screen)[0] = color; }

void uploadBgTiles(Engine screen, BgLayer layer, int first, const uint8_t *tiles, int count)
{
    DL_ASSERT(first >= 0 && first + count <= BG_TILES, "uploadBgTiles: tiles %d..%d out of range", first,
              first + count - 1);
    uint8_t *vram = reinterpret_cast<uint8_t *>(bgGetGfxPtr(bgIds[int(screen)][int(layer)]));
    copyToVram(tiles, vram + first * BG_TILE_BYTES, uint32_t(count * BG_TILE_BYTES));
}

void setBgPalette(Engine screen, int palette, int first, const uint16_t *colors, int count)
{
    uint16_t *entries = bgPaletteFor(screen) + palette * 16;
    for (int i = 0; i < count && first + i < 16; i++)
        entries[first + i] = colors[i];
}

int uploadImageTiles(Engine screen, const uint8_t *tiles, int count)
{
    const int first = imageVram[int(screen)].allocate(count);
    DL_ASSERT(first >= 0, "image tiles full (%s screen): can't fit %d tiles (%d of %d in use)",
              screen == Engine::Main ? "top" : "bottom", count, imageVram[int(screen)].used(), IMAGE_TILES);
    if (tiles)
        writeImageTiles(screen, first, tiles, count);
    return first;
}

void writeImageTiles(Engine screen, int at, const uint8_t *tiles, int count)
{
    uint8_t *vram = reinterpret_cast<uint8_t *>(bgGetGfxPtr(imageIds[int(screen)][0]));
    copyToVram(tiles, vram + at * IMAGE_TILE_BYTES, uint32_t(count * IMAGE_TILE_BYTES));
}

void freeImageTiles(Engine screen, int first)
{
    const bool freed = first > 0 && imageVram[int(screen)].free(first);
    DL_ASSERT(freed, "freeImageTiles: not an allocated run");
}

void setBgExtPalette(Engine screen, int palette, int first, const uint16_t *colors, int count)
{
    for (int i = 0; i < count && first + i < 256; i++)
        bgExtPalettes[int(screen)][palette & 15][first + i] = colors[i];
    bgExtDirty[int(screen)] |= uint16_t(1u << (palette & 15));
}

uint32_t ticks() { return cpuGetTiming(); } // timers 2+3 cascaded, at the bus clock (init)

uint32_t ticksToMicros(uint32_t t) { return uint32_t(uint64_t(t) * 1000000u / BUS_CLOCK); }

int frameTimePercent()
{
    // Each frame's work starts just after VBlank begins (line 192).
    int lines = (REG_VCOUNT - VBLANK_START + LINES_PER_FRAME) % LINES_PER_FRAME;
    return lines * 100 / LINES_PER_FRAME;
}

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

        for (int i = 0; i < s.spriteCount; i++)
        {
            const OamEntry &e = s.sprites[i];
            // OAM stores x in 9 bits and y in 8 bits; negative values wrap,
            // which is how the hardware shows sprites partly off the top/left.
            oamSet(oam, i, e.x & 0x1FF, e.y & 0xFF, e.priority, e.palette, spriteSize(e.width, e.height),
                   e.format == SpriteFormat::Bpp4 ? SpriteColorFormat_16Color : SpriteColorFormat_256Color,
                   spriteGfxFor(screen) + e.tiles.value * SPRITE_BLOCK_BYTES, e.matrix, e.doubleSize, false,
                   false, false, true); // mosaic on: the MOSAIC register's size decides (writeEffects)
            oamSetBlendMode(oam, i, e.translucent ? SpriteMode_Blended : SpriteMode_Normal);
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
            changed[s][layer] = std::memcmp(&map, &shownMaps[s][layer], sizeof(BgMap)) != 0;
            if (changed[s][layer])
                shownMaps[s][layer] = map;
        }
    bool imageChanged[ENGINE_COUNT][IMAGE_LAYERS];
    for (int s = 0; s < ENGINE_COUNT; s++)
        for (int layer = 0; layer < IMAGE_LAYERS; layer++)
        {
            const ImageLayerState &image = state.screens[s].images[layer];
            bgSetScroll(imageIds[s][layer], image.scrollX, image.scrollY); // written by bgUpdate, in VBlank
            if (layer == 0) // the text layer follows a slide (the renderer moved the rest)
                bgSetScroll(bgIds[s][int(BgLayer::Labels)], -state.screens[s].effects.slideX,
                            -state.screens[s].effects.slideY);
            imageChanged[s][layer] = image.version != shownImageVersions[s][layer];
            if (!imageChanged[s][layer])
                continue;
            shownImageVersions[s][layer] = image.version;
            const ImageMap &map = state.screens[s][ImageLayer(layer)];
            for (int r = 0; r < IMAGE_ROWS; r++) // into the hardware's two-block layout
            {
                std::memcpy(imageBlocks[s][layer][0][r], map.cells[r], 32 * sizeof(uint16_t));
                imageBlocks[s][layer][1][r][0] = map.cells[r][32];
            }
        }

    // 3. Wait for VBlank, then copy to the hardware while nothing is being drawn.
    swiWaitForVBlank();
    static bool mainOnBottom = false;
    if (state.mainOnBottom != mainOnBottom) // the engines trade screens: one register bit
    {
        mainOnBottom = state.mainOnBottom;
        if (mainOnBottom)
            lcdMainOnBottom();
        else
            lcdMainOnTop();
    }
    oamUpdate(&oamMain);
    oamUpdate(&oamSub);
    copyExtPalettes();
    copyBgExtPalettes();
    bgUpdate();
    for (Engine screen : {Engine::Main, Engine::Sub})
        writeEffects(screen, state[screen].effects);
    for (int s = 0; s < ENGINE_COUNT; s++)
        for (int layer = 0; layer < IMAGE_LAYERS; layer++)
            if (imageChanged[s][layer])
            {
                // The window's rows of each 32x32 block (block 1 starts 32 * 32 entries in).
                uint16_t *map = bgGetMapPtr(imageIds[s][layer]);
                copyToVram(imageBlocks[s][layer][0], map, sizeof imageBlocks[s][layer][0]);
                copyToVram(imageBlocks[s][layer][1], map + 32 * 32, sizeof imageBlocks[s][layer][1]);
            }
    for (int s = 0; s < ENGINE_COUNT; s++)
    {
        // Label strips drawn this frame first, then the maps that point at them.
        const BgTileUpload &u = state.screens[s].labelTiles;
        if (u.count > 0)
            uploadBgTiles(Engine(s), BgLayer::Labels, u.first, u.source, u.count);
        for (int layer = 0; layer < BG_LAYERS; layer++)
            if (changed[s][layer]) // the visible 24 rows: the first 24 * 32 entries of the map
                copyToVram(&shownMaps[s][layer], bgGetMapPtr(bgIds[s][layer]), sizeof(BgMap));
    }
}

} // namespace platform
