// SoftSpriteEngine: a software copy of the parts of the DS display the engine
// uses, so the PC host can draw exactly what the DS would. PC only.
//
// Per screen it keeps what the DS keeps in hardware:
//   - sprite VRAM: 128 KB, allocated in 128-byte blocks (as with 1D/128 mapping),
//     so "sprite VRAM full" happens at the same point as on the DS;
//   - the 256-colour sprite palette and the backdrop colour;
//   - a 32x24 text grid standing in for the debug console's background layer.
// render() turns a DisplayState into two 256x192 images, following the sprite
// engine's rules (GBATEK): OAM order decides who is on top, x wraps at 512 and
// y at 256, and affine sprites are drawn backwards, from screen pixel to
// texture pixel, with the fx8 matrix (walkthrough: docs/pc-host.html, section 2).
//
// Keep this file free of SDL: platform.cpp puts the images in a window, and the
// PC tests compile this one file of platform/pc to check pixels (tools/test.mk).

#pragma once

#include "duality/platform/display_state.h"

#include <cstdint>
#include <vector>

class SoftSpriteEngine
{
public:
    static constexpr int WIDTH = 256, HEIGHT = 192;
    static constexpr int VRAM_BYTES = 128 * 1024;
    static constexpr int BLOCK_BYTES = 128; // allocation unit; TileHandle = block index
    static constexpr int TEXT_COLS = 32, TEXT_ROWS = 24;

    SoftSpriteEngine();

    // --- VRAM and palettes (the platform:: functions forward here) ----------------
    TileHandle upload(Screen screen, const uint8_t *tiledPixels, int width, int height);
    void free(Screen screen, TileHandle tiles);
    void setPalette(Screen screen, int first, const uint16_t *colors, int count);
    void setBackdrop(Screen screen, uint16_t color);
    int vramBytesUsed(Screen screen) const;

    // --- Text layer (bottom screen, behind sprites, like the DS console) -----------
    // Writes text at (row, col); wraps at the right edge like the console.
    void print(int row, int col, const char *text);
    void clearText();

    // --- Drawing -------------------------------------------------------------------
    // One image per screen, WIDTH * HEIGHT pixels, 0xAARRGGBB.
    void render(const DisplayState &state, uint32_t *top, uint32_t *bottom) const;

    // DS colour (5 bits per channel) -> 0xFFRRGGBB.
    static uint32_t toArgb(uint16_t color);

    // PC-only overlays (not DS behaviour): draws `text` into an image on the
    // 8x8 character grid, each character cell filled with `background` first.
    static void drawText(uint32_t *image, int row, int col, const char *text, uint32_t color,
                         uint32_t background);

private:
    struct ScreenMemory
    {
        std::vector<uint8_t> vram = std::vector<uint8_t>(VRAM_BYTES);
        std::vector<uint16_t> runLength = std::vector<uint16_t>(VRAM_BYTES / BLOCK_BYTES); // blocks owned by an
        std::vector<uint8_t> used = std::vector<uint8_t>(VRAM_BYTES / BLOCK_BYTES);       // upload starting here
        uint16_t palette[256] = {};
        uint16_t backdrop = 0;
    };

    void renderScreen(const ScreenState &state, const ScreenMemory &memory, bool withText, uint32_t *out) const;
    void drawSprite(const OamEntry &e, const AffineMatrix *m, const ScreenMemory &memory, uint32_t *out,
                    bool *covered) const;

    ScreenMemory screens_[SCREEN_COUNT];
    char text_[TEXT_ROWS][TEXT_COLS];
};
