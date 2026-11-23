// DS implementation of the platform interface.

#include "duality/platform/platform.h"

#include "duality/core/assert.h"
#include "duality/core/debug.h"

#include <initializer_list>
#include <nds.h>

#include <cstdarg>
#include <cstdio>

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

OamState *oamFor(Screen screen) { return screen == Screen::Top ? &oamMain : &oamSub; }
uint16_t *spritePaletteFor(Screen screen) { return screen == Screen::Top ? SPRITE_PALETTE : SPRITE_PALETTE_SUB; }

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
void copyToVram(const void *source, void *vram, uint32_t bytes)
{
    DC_FlushRange(source, bytes);
    dmaCopy(source, vram, bytes);
}

} // namespace

void init()
{
    videoSetMode(MODE_0_2D);
    vramSetBankA(VRAM_A_MAIN_SPRITE); // 128 KB of sprite graphics for the top screen
    vramSetBankD(VRAM_D_SUB_SPRITE);  // 128 KB for the bottom screen
    consoleDemoInit();                // bottom screen: debug text layer (VRAM bank C)

    // 1D mapping with 128-byte granularity: sprites can use all 128 KB of each bank.
    oamInit(&oamMain, SpriteMapping_1D_128, false);
    oamInit(&oamSub, SpriteMapping_1D_128, false);
    lcdMainOnTop();
    cpuStartTiming(2); // timers 2 and 3, cascaded into a 32-bit counter (platform::ticks)
}

const ScreenLayout &screenLayout() { return LAYOUT; }

void pollInput(input::RawInput &raw)
{
    scanKeys();
    uint32_t keys = keysHeld();

    raw.buttons = keys & BUTTON_BITS;
    raw.touching = keys & KEY_TOUCH;
    if (raw.touching)
    {
        touchPosition t;
        touchRead(&t);
        raw.touchX = t.px;
        raw.touchY = t.py;
    }
}

TileHandle uploadTiles(Screen screen, const uint8_t *pixels, int width, int height)
{
    OamState *oam = oamFor(screen);
    uint16_t *vram = oamAllocateGfx(oam, spriteSize(width, height), SpriteColorFormat_256Color);
    DL_ASSERT(vram != nullptr, "sprite VRAM full (%s screen): can't fit %dx%d",
              screen == Screen::Top ? "top" : "bottom", width, height);
    copyToVram(pixels, vram, uint32_t(width * height)); // 8bpp: one byte per pixel
    return TileHandle{int32_t(oamGfxPtrToOffset(oam, vram))};
}

void freeTiles(Screen screen, TileHandle tiles)
{
    OamState *oam = oamFor(screen);
    oamFreeGfx(oam, oamGetGfxPtr(oam, tiles.value));
}

void setSpritePalette(Screen screen, int first, const uint16_t *colors, int count)
{
    uint16_t *palette = spritePaletteFor(screen);
    for (int i = 0; i < count; i++) // 16-bit CPU writes: no DMA, no cache issue
        palette[first + i] = colors[i];
}

void setBackdrop(Screen screen, uint16_t color)
{
    (screen == Screen::Top ? BG_PALETTE : BG_PALETTE_SUB)[0] = color;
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
    for (Screen screen : {Screen::Top, Screen::Bottom})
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
            oamSet(oam, i, e.x & 0x1FF, e.y & 0xFF, 0, 0, spriteSize(e.width, e.height),
                   SpriteColorFormat_256Color, oamGetGfxPtr(oam, e.tiles.value),
                   e.matrix, e.doubleSize, false, false, false, false);
        }

        // Hide the rest. (Careful: oamClear's count 0 means "all", not "none".)
        if (s.spriteCount < MAX_SPRITES)
            oamClear(oam, s.spriteCount, MAX_SPRITES - s.spriteCount);
    }

    // 2. Wait for VBlank, then copy to the hardware while nothing is being drawn.
    swiWaitForVBlank();
    oamUpdate(&oamMain);
    oamUpdate(&oamSub);
}

} // namespace platform

namespace debug {

void printAt(int row, int col, const char *fmt, ...)
{
    // The console understands ANSI cursor movement: ESC [ row ; col H
    std::printf("\x1b[%d;%dH", row, col);
    va_list args;
    va_start(args, fmt);
    std::vprintf(fmt, args);
    va_end(args);
}

} // namespace debug
