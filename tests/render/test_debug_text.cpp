// Tests for debug text (render/text/debug_text.h): font8x8 as background tiles, and
// debug::printAt writing map entries.

#include "duality/core/debug.h"
#include "duality/platform/pc/ds_display/display_emulator.h"
#include "duality/render/text/debug_text.h"
#include "tests/check.h"

#include <vector>

namespace {

uint16_t cell(int row, int col) { return debug_text::map().cells[row][col]; }
uint16_t entryFor(char c) { return bgEntry(c - 32, debug_text::DEBUG_PALETTE); }

} // namespace

TEST(debug_font_tiles_are_4bpp_font8x8)
{
    std::vector<uint8_t> tiles(debug_text::CHAR_COUNT * BG_TILE_BYTES);
    debug_text::buildFontTiles(tiles.data());

    // 'H' row 0 in font8x8 is 0x33: pixels 0, 1, 4, 5 (bit 0 is the leftmost).
    const uint8_t *h = tiles.data() + ('H' - 32) * BG_TILE_BYTES;
    CHECK(h[0] == 0x11 && h[1] == 0x00 && h[2] == 0x11 && h[3] == 0x00);
    // Row 7 of 'H' is empty; the space is all empty.
    CHECK(h[28] == 0 && h[29] == 0 && h[30] == 0 && h[31] == 0);
    for (int i = 0; i < BG_TILE_BYTES; i++)
        CHECK(tiles[size_t(i)] == 0);
}

TEST(debug_print_writes_map_entries)
{
    debug_text::clear();
    debug::printAt(2, 3, "Hi %d", 5);
    CHECK(cell(2, 3) == entryFor('H') && cell(2, 4) == entryFor('i') && cell(2, 6) == entryFor('5'));
    CHECK(cell(2, 7) == 0);

    debug::printAt(0, 30, "abc"); // wraps at the right edge, like the old console
    CHECK(cell(0, 30) == entryFor('a') && cell(0, 31) == entryFor('b') && cell(1, 0) == entryFor('c'));

    debug::printAt(5, 0, "x\ny\x01"); // '\n' starts the next row; unprintable characters show as '?'
    CHECK(cell(5, 0) == entryFor('x') && cell(6, 0) == entryFor('y') && cell(6, 1) == entryFor('?'));

    debug::printAt(23, 31, "ab"); // past the last row: dropped, no crash
    debug::printAt(-1, 0, "z");   // off the top: dropped
    CHECK(cell(23, 31) == entryFor('a'));

    debug_text::clear();
    CHECK(cell(2, 3) == 0);
}

TEST(debug_text_drawn_by_the_soft_engine)
{
    std::vector<uint8_t> tiles(debug_text::CHAR_COUNT * BG_TILE_BYTES);
    debug_text::buildFontTiles(tiles.data());
    DisplayEmulator e;
    e.uploadBgTiles(Engine::Sub, BgLayer::Debug, 0, tiles.data(), debug_text::CHAR_COUNT);
    e.setBgPalette(Engine::Sub, debug_text::DEBUG_PALETTE, 1, &debug_text::INK, 1);

    debug_text::clear();
    debug::printAt(0, 1, "H");
    DisplayState d;
    d[Engine::Sub][BgLayer::Debug] = debug_text::map();
    std::vector<uint32_t> top(256 * 192), bottom(256 * 192);
    e.render(d, top.data(), bottom.data());
    CHECK(bottom[8] == 0xFFFFFFFFu && bottom[9] == 0xFFFFFFFFu); // 'H' at column 1: pixels 0 and 1 of row 0
    CHECK(bottom[10] == 0xFF000000u);                            // pixel 2: the (black) backdrop
    debug_text::clear();
}
