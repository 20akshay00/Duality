#include "duality/render/text/debug_text.h"

#include "duality/core/debug.h"
#include "duality/platform/platform.h"

#include <cstdarg>
#include <cstdio>
#include <initializer_list> // for (x : {a, b})

namespace {
// Defines font8x8_basic[128][8]: one byte per row, bit 0 = the leftmost pixel.
// It's C: values like 0xFF in a `char` table are "narrowing" in C++, so that
// check is relaxed for this one include (the vendored file stays unmodified).
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wnarrowing"
#include "third_party/font8x8/font8x8_basic.h"
#pragma GCC diagnostic pop

BgMap map_;
} // namespace

namespace debug_text {

void buildFontTiles(uint8_t *out)
{
    for (int i = 0; i < CHAR_COUNT; i++)
    {
        const char *glyph = font8x8_basic[FIRST_CHAR + i];
        uint8_t *tile = out + i * BG_TILE_BYTES;
        for (int y = 0; y < 8; y++)
        {
            const uint8_t bits = uint8_t(glyph[y]); // char is signed on the PC, unsigned on the DS
            for (int x = 0; x < 8; x += 2)          // two pixels per byte, the left one in the low nibble
                tile[y * 4 + x / 2] = uint8_t(((bits >> x) & 1) | (((bits >> (x + 1)) & 1) << 4));
        }
    }
}

void relayout(Engine s)
{
    static uint8_t tiles[CHAR_COUNT * BG_TILE_BYTES]; // static: 3 KB is a lot of DS stack
    buildFontTiles(tiles);
    platform::uploadBgTiles(s, BgLayer::Debug, 0, tiles, CHAR_COUNT);
    platform::setBgPalette(s, DEBUG_PALETTE, 1, &INK, 1);
}

void init()
{
    for (Engine s : {Engine::Main, Engine::Sub})
        relayout(s);
}

const BgMap &map() { return map_; }

void clear() { map_ = BgMap{}; }

} // namespace debug_text

namespace debug {

void printAt(int row, int col, const char *fmt, ...)
{
    char text[256];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(text, sizeof text, fmt, args);
    va_end(args);

    // Like the old console: '\n' starts the next row, and text wraps at the right edge.
    for (const char *p = text; *p && row < BG_ROWS; p++)
    {
        if (*p == '\n')
        {
            row++;
            col = 0;
            continue;
        }
        int c = uint8_t(*p);
        if (c < debug_text::FIRST_CHAR || c >= debug_text::FIRST_CHAR + debug_text::CHAR_COUNT)
            c = '?';
        if (row >= 0 && col >= 0)
            map_.cells[row][col] = bgEntry(c - debug_text::FIRST_CHAR, debug_text::DEBUG_PALETTE);
        if (++col == BG_COLS)
        {
            col = 0;
            row++;
        }
    }
}

} // namespace debug
