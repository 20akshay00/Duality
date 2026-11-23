#include "duality/platform/pc/soft_sprite_engine.h"

#include "duality/core/assert.h"

#include <cstring>

namespace {
// Public-domain 8x8 font (third_party/font8x8): defines font8x8_basic[128][8].
// Included inside an anonymous namespace so the table is private to this file.
// It's C: values like 0xFF in a `char` table are "narrowing" in C++, so that
// check is relaxed for this one include (the vendored file stays unmodified).
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wnarrowing"
#include "third_party/font8x8/font8x8_basic.h"
#pragma GCC diagnostic pop

constexpr uint32_t TEXT_COLOR = 0xFFFFFFFFu; // the DS console's default: white
} // namespace

SoftSpriteEngine::SoftSpriteEngine() { clearText(); }

uint32_t SoftSpriteEngine::toArgb(uint16_t color)
{
    // 5-bit channels -> 8 bits: repeat the top bits in the bottom (31 -> 255, 0 -> 0).
    auto expand = [](uint32_t c) { return (c << 3) | (c >> 2); };
    uint32_t r = expand(color & 31), g = expand((color >> 5) & 31), b = expand((color >> 10) & 31);
    return 0xFF000000u | (r << 16) | (g << 8) | b;
}

// --- VRAM -----------------------------------------------------------------------------

TileHandle SoftSpriteEngine::upload(Screen screen, const uint8_t *tiledPixels, int width, int height)
{
    ScreenMemory &m = screens_[int(screen)];
    const int bytes = width * height; // 8 bits per pixel
    const int need = (bytes + BLOCK_BYTES - 1) / BLOCK_BYTES;
    const int blocks = int(m.used.size());

    // First fit: the lowest run of free blocks that is long enough.
    for (int start = 0; start + need <= blocks; start++)
    {
        int run = 0;
        while (run < need && !m.used[size_t(start + run)])
            run++;
        if (run < need)
        {
            start += run; // skip past the used block that ended the run
            continue;
        }
        for (int i = 0; i < need; i++)
            m.used[size_t(start + i)] = 1;
        m.runLength[size_t(start)] = uint16_t(need);
        std::memcpy(m.vram.data() + size_t(start) * BLOCK_BYTES, tiledPixels, size_t(bytes));
        return TileHandle{start};
    }
    DL_PANIC("sprite VRAM full (%s screen): can't fit %dx%d", screen == Screen::Top ? "top" : "bottom",
             width, height);
}

void SoftSpriteEngine::free(Screen screen, TileHandle tiles)
{
    ScreenMemory &m = screens_[int(screen)];
    DL_ASSERT(tiles.valid() && m.runLength[size_t(tiles.value)] > 0, "freeTiles: not an allocated block");
    for (int i = 0; i < m.runLength[size_t(tiles.value)]; i++)
        m.used[size_t(tiles.value + i)] = 0;
    m.runLength[size_t(tiles.value)] = 0;
}

int SoftSpriteEngine::vramBytesUsed(Screen screen) const
{
    int used = 0;
    for (uint8_t u : screens_[int(screen)].used)
        used += u;
    return used * BLOCK_BYTES;
}

void SoftSpriteEngine::setPalette(Screen screen, int first, const uint16_t *colors, int count)
{
    for (int i = 0; i < count && first + i < 256; i++)
        screens_[int(screen)].palette[first + i] = colors[i];
}

void SoftSpriteEngine::setBackdrop(Screen screen, uint16_t color) { screens_[int(screen)].backdrop = color; }

// --- Text --------------------------------------------------------------------------------

void SoftSpriteEngine::clearText() { std::memset(text_, ' ', sizeof text_); }

void SoftSpriteEngine::print(int row, int col, const char *text)
{
    for (; *text && row < TEXT_ROWS; text++)
    {
        if (*text == '\n')
        {
            row++;
            col = 0;
            continue;
        }
        if (row >= 0 && col >= 0)
            text_[row][col] = *text;
        if (++col == TEXT_COLS) // the console wraps at the right edge
        {
            col = 0;
            row++;
        }
    }
}

// --- Drawing -------------------------------------------------------------------------------

void SoftSpriteEngine::render(const DisplayState &state, uint32_t *top, uint32_t *bottom) const
{
    renderScreen(state[Screen::Top], screens_[0], false, top);
    renderScreen(state[Screen::Bottom], screens_[1], true, bottom); // the console is on the bottom screen
}

void SoftSpriteEngine::renderScreen(const ScreenState &state, const ScreenMemory &memory, bool withText,
                                    uint32_t *out) const
{
    // 1. Backdrop.
    const uint32_t backdrop = toArgb(memory.backdrop);
    for (int i = 0; i < WIDTH * HEIGHT; i++)
        out[i] = backdrop;

    // 2. The text layer: a background, so behind every sprite.
    if (withText)
        for (int row = 0; row < TEXT_ROWS; row++)
            for (int col = 0; col < TEXT_COLS; col++)
            {
                const char *glyph = font8x8_basic[uint8_t(text_[row][col]) & 127];
                for (int gy = 0; gy < 8; gy++)
                    for (int gx = 0; gx < 8; gx++)
                        if (glyph[gy] & (1 << gx)) // bit 0 is the leftmost pixel
                            out[(row * 8 + gy) * WIDTH + col * 8 + gx] = TEXT_COLOR;
            }

    // 3. Sprites, front to back: sprite 0 is on top, so each pixel keeps the
    //    first sprite that covers it.
    bool covered[WIDTH * HEIGHT] = {};
    for (int i = 0; i < state.spriteCount; i++)
    {
        const OamEntry &e = state.sprites[i];
        const AffineMatrix *m = e.matrix >= 0 && e.matrix < state.matrixCount ? &state.matrices[e.matrix] : nullptr;
        drawSprite(e, m, memory, out, covered);
    }
}

void SoftSpriteEngine::drawSprite(const OamEntry &e, const AffineMatrix *m, const ScreenMemory &memory,
                                  uint32_t *out, bool *covered) const
{
    if (!e.tiles.valid())
        return;
    const int w = e.width, h = e.height;
    const int boxW = m && e.doubleSize ? 2 * w : w; // the area the hardware scans
    const int boxH = m && e.doubleSize ? 2 * h : h;
    const int x0 = e.x & 0x1FF, y0 = e.y & 0xFF;    // OAM keeps 9 bits of x and 8 of y
    const uint8_t *tiles = memory.vram.data() + size_t(e.tiles.value) * BLOCK_BYTES;
    const int tilesPerRow = w / 8;

    for (int r = 0; r < boxH; r++)
    {
        const int sy = (y0 + r) & 0xFF; // past line 255 wraps to the top: the "ghost" the renderer avoids
        if (sy >= HEIGHT)
            continue;
        for (int c = 0; c < boxW; c++)
        {
            const int sx = (x0 + c) & 0x1FF; // x 256..511 wraps around to the left edge
            if (sx >= WIDTH || covered[sy * WIDTH + sx])
                continue;

            int tx = c, ty = r;
            if (m)
            {
                // Backwards: which texture pixel lands here? (pc-host.html, section 2)
                const int dx = c - boxW / 2, dy = r - boxH / 2;
                tx = ((m->pa * dx + m->pb * dy) >> 8) + w / 2;
                ty = ((m->pc * dx + m->pd * dy) >> 8) + h / 2;
                if (tx < 0 || tx >= w || ty < 0 || ty >= h)
                    continue;
            }
            const uint8_t index = tiles[((ty / 8) * tilesPerRow + tx / 8) * 64 + (ty % 8) * 8 + tx % 8];
            if (index == 0)
                continue; // transparent
            out[sy * WIDTH + sx] = toArgb(memory.palette[index]);
            covered[sy * WIDTH + sx] = true;
        }
    }
}

// --- PC-only overlay text ------------------------------------------------------------------

void SoftSpriteEngine::drawText(uint32_t *image, int row, int col, const char *text, uint32_t color,
                                uint32_t background)
{
    for (; *text && col < TEXT_COLS; text++, col++)
    {
        if (row < 0 || row >= TEXT_ROWS || col < 0)
            continue;
        const char *glyph = font8x8_basic[uint8_t(*text) & 127];
        for (int gy = 0; gy < 8; gy++)
            for (int gx = 0; gx < 8; gx++)
                image[(row * 8 + gy) * WIDTH + col * 8 + gx] = (glyph[gy] & (1 << gx)) ? color : background;
    }
}
