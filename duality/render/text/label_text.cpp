#include "duality/render/text/label_text.h"

#include "duality/core/assert.h"
#include "duality/core/math/scalar/scalar.h"
#include "duality/platform/platform.h"
#include "duality/render/text/font.h"

#include <array>
#include <cstring>

namespace {

struct PaletteSlot
{
    Color ink, edge;
    int users = 0;
};

struct ScreenLabelTiles
{
    PaletteSlot palettes[label_text::PALETTES];
    uint8_t used[BG_TILES] = {1}; // tile 0: always blank, never handed out
    // RAM copy of the layer's tiles, as 32-bit words: one word is one 8-pixel row
    // of a tile (4 bits per pixel, the leftmost pixel in the lowest bits).
    uint32_t tiles[BG_TILES * BG_TILE_BYTES / 4] = {};
    int dirtyFirst = BG_TILES, dirtyEnd = 0; // tiles drawn since the last upload
};

ScreenLabelTiles screens[ENGINE_COUNT];

constexpr int WORDS_PER_TILE = BG_TILE_BYTES / 4; // 8: one per row

// A byte of glyph image (4 pixels at 2 bits) -> the same 4 pixels at 4 bits.
constexpr std::array<uint16_t, 256> makeExpand()
{
    std::array<uint16_t, 256> t{};
    for (int b = 0; b < 256; b++)
        for (int k = 0; k < 4; k++)
            t[size_t(b)] = uint16_t(t[size_t(b)] | (((b >> (2 * k)) & 3) << (4 * k)));
    return t;
}
constexpr std::array<uint16_t, 256> EXPAND = makeExpand();


const char *screenName(int s) { return s == 0 ? "top" : "bottom"; }

Color tints[ENGINE_COUNT] = {Color::white(), Color::white()};

// A label palette's two colours, through the screen's tint: entries 2 (Font::EDGE) and 3 (Font::INK).
void uploadPalette(int s, int slot)
{
    const PaletteSlot &p = screens[s].palettes[slot];
    const uint16_t colors[2] = {tints[s].tint(p.edge.value), tints[s].tint(p.ink.value)};
    platform::setBgPalette(Engine(s), slot, Font::EDGE, colors, 2);
}

int acquirePalette(int s, Color ink, Color edge)
{
    ScreenLabelTiles &st = screens[s];
    int free = -1;
    for (int i = 0; i < label_text::PALETTES; i++)
    {
        PaletteSlot &p = st.palettes[i];
        if (p.users > 0 && p.ink == ink && p.edge == edge)
        {
            p.users++;
            return i;
        }
        if (p.users == 0 && free < 0)
            free = i;
    }
    DL_ASSERT(free >= 0, "labels: more than %d colour pairs on the %s screen", label_text::PALETTES, screenName(s));
    st.palettes[free] = {ink, edge, 1};
    uploadPalette(s, free);
    return free;
}

void releasePalette(int s, int slot)
{
    if (slot >= 0)
        screens[s].palettes[slot].users--;
}

// First fit: the lowest run of `count` free tiles.
int allocTiles(int s, int count)
{
    ScreenLabelTiles &st = screens[s];
    for (int start = 1; start + count <= BG_TILES; start++)
    {
        int run = 0;
        while (run < count && !st.used[start + run])
            run++;
        if (run == count)
        {
            std::memset(st.used + start, 1, size_t(count));
            return start;
        }
        start += run; // skip past the used tile that ended the run
    }
    DL_PANIC("labels: no room for %d more tiles on the %s screen (%d of %d in use)", count, screenName(s),
             label_text::tilesUsed(Engine(s)), BG_TILES - 1);
}

void freeTiles(int s, int first, int count) { std::memset(screens[s].used + first, 0, size_t(count)); }

// The text into the strip: `cols` x `rows` tiles. Glyph rows are expanded 8
// pixels at a time into a 32-bit word, shifted to their position and ORed into
// at most two tile rows. OR is enough for "ink wins over a neighbour's outline"
// because the values are chosen for it: EDGE | INK = 2 | 3 = 3 = INK.
void drawText(const char *text, const Font &font, int s, int penX, const label_text::TileStrip &d)
{
    static_assert((Font::EDGE | Font::INK) == Font::INK, "drawing relies on OR keeping ink");
    ScreenLabelTiles &st = screens[s];
    uint32_t *strip = st.tiles + d.firstTile * WORDS_PER_TILE;
    std::memset(strip, 0, size_t(d.cols * d.rows * BG_TILE_BYTES));

    int pen = penX;
    for (const char *p = text; *p; p++)
    {
        const FontGlyph &g = font.glyph(uint8_t(*p));
        const int left = pen + g.x;   // >= 0: the layout starts the pen right of the leftmost pixel
        const int bytesPerRow = (g.width + 3) / 4;
        for (int y = 0; y < g.height; y++)
        {
            const int py = d.offsetY + g.y + y; // within the strip by construction (layout)
            uint32_t *row = strip + (py / 8) * d.cols * WORDS_PER_TILE + py % 8;
            const uint8_t *src = font.imageRow(g, y);
            for (int b = 0; b < bytesPerRow; b += 2) // 8 pixels at a time
            {
                uint32_t w = EXPAND[src[b]];
                if (b + 1 < bytesPerRow)
                    w |= uint32_t(EXPAND[src[b + 1]]) << 16;
                if (w == 0)
                    continue;
                const int x = left + b * 4, col = x / 8, shift = (x % 8) * 4;
                if (col < d.cols)
                    row[col * WORDS_PER_TILE] |= w << shift;
                if (shift != 0 && col + 1 < d.cols)
                    row[(col + 1) * WORDS_PER_TILE] |= w >> (32 - shift);
            }
        }
        pen += g.advance;
    }
    const int end = d.firstTile + d.cols * d.rows;
    if (d.firstTile < st.dirtyFirst)
        st.dirtyFirst = d.firstTile;
    if (end > st.dirtyEnd)
        st.dirtyEnd = end;
}

// The text's pixel extent with the pen starting at 0: outline pixels may reach
// left of the pen, so the extent starts at minX (<= 0 for most fonts).
void measure(const char *text, const Font &font, label_text::TileStrip &d)
{
    int minX = 0, maxX = 0, pen = 0;
    bool any = false;
    for (const char *p = text; *p; p++)
    {
        const FontGlyph &g = font.glyph(uint8_t(*p));
        if (g.width > 0)
        {
            const int left = pen + g.x, right = pen + g.x + g.width;
            minX = any && minX < left ? minX : left;
            maxX = any && maxX > right ? maxX : right;
            any = true;
        }
        pen += g.advance;
    }
    d.minX = int16_t(minX);
    d.width = int16_t(any ? maxX - minX : 0);
}

} // namespace

namespace label_text {

bool update(const TextBox &box, TileStrip &d, const ScreenLayout &layout, DisplayState &out)
{
    if (!box.visible)
        return false; // keeps its strip, ready to reappear

    const Font *font = box.font ? box.font : Font::find(Font::DEFAULT_NAME);
    DL_ASSERT(font, "label '%s': no font, and the default font '%s' isn't in this build", box.name,
              Font::DEFAULT_NAME);

    // Which screen: the one the text's y falls on.
    const int x = box.x, y = box.y;
    int s = -1;
    for (int i = 0; i < ENGINE_COUNT; i++)
        if (y >= layout.worldTop[i] && y < layout.worldTop[i] + layout.height)
            s = i;
    if (s < 0)
        return false; // in the gap or off the screens

    if (d.changed) // new text or font: measure again (otherwise the last measurement holds)
        measure(box.text, *font, d);
    if (d.width == 0)
        return false; // empty or all spaces: nothing to show
    const int width = d.width < layout.width ? d.width : layout.width; // at most a screen: the rest isn't drawn

    const int boxLeft = box.align == Align::Left ? x : box.align == Align::Right ? x - width : x - width / 2;
    const int boxTop = y - layout.worldTop[s];
    const int col0 = floorDiv(boxLeft, 8), row0 = floorDiv(boxTop, 8);
    const int offsetX = boxLeft - col0 * 8, offsetY = boxTop - row0 * 8;
    const int cols = (offsetX + width + 7) / 8, rows = (offsetY + font->lineHeight() + 7) / 8;

    // Redraw if anything about the strip's pixels changed.
    const bool redraw = d.changed || d.screen != s || d.offsetX != offsetX || d.offsetY != offsetY ||
                        d.cols != cols || d.rows != rows;
    if (redraw)
    {
        if (d.screen != s && d.screen >= 0)
        {
            const int16_t minX = d.minX, w = d.width;
            release(d);
            d.minX = minX; // keep the measurement: the text didn't change
            d.width = w;
        }
        if (d.capacity < cols * rows)
        {
            if (d.capacity > 0)
                freeTiles(s, d.firstTile, d.capacity);
            d.firstTile = uint16_t(allocTiles(s, cols * rows));
            d.capacity = uint16_t(cols * rows);
        }
        d.screen = int8_t(s);
        d.cols = uint8_t(cols);
        d.rows = uint8_t(rows);
        d.offsetX = int8_t(offsetX);
        d.offsetY = int8_t(offsetY);
        d.changed = false;
        drawText(box.text, *font, s, offsetX - d.minX, d);
    }
    // The colours are the palette's, not the pixels': a new pair (a tint being tweened) only
    // changes the palette the cells name.
    const ScreenLabelTiles &st = screens[s];
    if (d.palette < 0 || st.palettes[d.palette].ink.value != box.ink.value ||
        st.palettes[d.palette].edge.value != box.edge.value)
    {
        const int8_t old = d.palette;
        d.palette = int8_t(acquirePalette(s, Color(box.ink.value), Color(box.edge.value)));
        releasePalette(s, old);
    }

    // The strip's cells into the map, clipped at the screen's edges.
    BgMap &map = out[Engine(s)][BgLayer::Labels];
    for (int r = 0; r < rows; r++)
    {
        const int row = row0 + r;
        if (row < 0 || row >= BG_ROWS)
            continue;
        for (int c = 0; c < cols; c++)
        {
            const int col = col0 + c;
            if (col >= 0 && col < BG_COLS)
                map.cells[row][col] = bgEntry(d.firstTile + r * cols + c, d.palette);
        }
    }
    return redraw;
}

void takeUploads(DisplayState &out, Screens drawn)
{
    for (int s = 0; s < ENGINE_COUNT; s++)
    {
        if (!includes(drawn, Engine(s)))
            continue;
        ScreenLabelTiles &st = screens[s];
        BgTileUpload &u = out.screens[s].labelTiles;
        u = {};
        if (st.dirtyEnd > st.dirtyFirst)
            u = {reinterpret_cast<const uint8_t *>(st.tiles + st.dirtyFirst * WORDS_PER_TILE),
                 uint16_t(st.dirtyFirst), uint16_t(st.dirtyEnd - st.dirtyFirst)};
        st.dirtyFirst = BG_TILES;
        st.dirtyEnd = 0;
    }
}

void release(TileStrip &d)
{
    if (d.screen >= 0)
    {
        releasePalette(d.screen, d.palette);
        if (d.capacity > 0)
            freeTiles(d.screen, d.firstTile, d.capacity);
    }
    d = TileStrip{}; // changed = true: measured and drawn afresh next time
}

int tilesUsed(Engine screen)
{
    int n = 0;
    for (int i = 1; i < BG_TILES; i++)
        n += screens[int(screen)].used[i];
    return n;
}

void setScreenTint(Engine screen, Color tint)
{
    const int s = int(screen);
    if (tints[s].value == tint.value)
        return;
    tints[s] = Color(tint.value);
    for (int i = 0; i < PALETTES; i++)
        if (screens[s].palettes[i].users > 0)
            uploadPalette(s, i);
}

void relayout(Engine screen)
{
    ScreenLabelTiles &st = screens[int(screen)];
    st.dirtyFirst = 0;
    st.dirtyEnd = 0;
    for (int i = 0; i < BG_TILES; i++)
        if (st.used[i])
            st.dirtyEnd = i + 1;
}

int palettesUsed(Engine screen)
{
    int n = 0;
    for (const PaletteSlot &p : screens[int(screen)].palettes)
        n += p.users > 0;
    return n;
}

} // namespace label_text
