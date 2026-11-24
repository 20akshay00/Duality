#include "duality/render/label_text.h"

#include "duality/core/assert.h"
#include "duality/platform/platform.h"
#include "duality/render/font.h"
#include "duality/scene/label.h"

#include <cstring>

namespace {

struct PaletteSlot
{
    Color ink, edge;
    int users = 0;
};

struct ScreenText
{
    PaletteSlot palettes[label_text::PALETTES];
    uint8_t used[BG_TILES] = {1}; // tile 0: always blank, never handed out
    uint8_t tiles[BG_TILES * BG_TILE_BYTES] = {}; // RAM copy of the layer's tiles
    int dirtyFirst = BG_TILES, dirtyEnd = 0;      // tiles drawn since the last upload
};

ScreenText screens[SCREEN_COUNT];

int floorDiv8(int v) { return v >= 0 ? v / 8 : -((7 - v) / 8); }

const char *screenName(int s) { return s == 0 ? "top" : "bottom"; }

int acquirePalette(int s, Color ink, Color edge)
{
    ScreenText &st = screens[s];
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
    const uint16_t colors[2] = {ink.value, edge.value}; // entries 1 (Font::INK) and 2 (Font::EDGE)
    platform::setBgPalette(Screen(s), free, 1, colors, 2);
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
    ScreenText &st = screens[s];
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
             label_text::tilesUsed(Screen(s)), BG_TILES - 1);
}

void freeTiles(int s, int first, int count) { std::memset(screens[s].used + first, 0, size_t(count)); }

// The strip's pixels: 4bpp tiles, `cols` per row, two pixels per byte (left one low).
void drawText(const Label &label, const Font &font, int s, int penX, const Label::Drawn &d)
{
    ScreenText &st = screens[s];
    uint8_t *strip = st.tiles + d.firstTile * BG_TILE_BYTES;
    const int stripW = d.cols * 8, stripH = d.rows * 8;
    std::memset(strip, 0, size_t(d.cols * d.rows * BG_TILE_BYTES));

    int pen = penX;
    for (const char *p = label.text(); *p; p++)
    {
        const FontGlyph &g = font.glyph(uint8_t(*p));
        for (int y = 0; y < g.height; y++)
        {
            const int py = d.offsetY + g.y + y;
            if (py < 0 || py >= stripH)
                continue;
            for (int x = 0; x < g.width; x++)
            {
                const int v = font.pixel(g, x, y);
                const int px = pen + g.x + x;
                if (v == 0 || px < 0 || px >= stripW)
                    continue;
                uint8_t &pair = strip[((py / 8) * d.cols + px / 8) * BG_TILE_BYTES + (py % 8) * 4 + (px % 8) / 2];
                const int shift = (px & 1) * 4;
                const int old = (pair >> shift) & 15;
                if (old == 0 || v == Font::INK) // ink wins over a neighbour's outline
                    pair = uint8_t((pair & ~(15 << shift)) | (v << shift));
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

} // namespace

namespace label_text {

void update(const Label &label, const ScreenLayout &layout, DisplayState &out)
{
    Label::Drawn &d = label.drawn;
    if (!label.isVisibleInTree())
        return; // keeps its strip, ready to reappear

    const Font *font = label.font() ? label.font() : Font::find(Font::DEFAULT_NAME);
    DL_ASSERT(font, "label '%s': no font, and the default font '%s' isn't in this build", label.name(),
              Font::DEFAULT_NAME);

    // Which screen: the one the label's global y falls on.
    const Vec2 &origin = label.globalTransform().origin;
    const int x = origin.x.raw() >> 12, y = origin.y.raw() >> 12;
    int s = -1;
    for (int i = 0; i < SCREEN_COUNT; i++)
        if (y >= layout.worldTop[i] && y < layout.worldTop[i] + layout.height)
            s = i;
    if (s < 0)
        return; // in the gap or off the screens

    // The text's pixel extent with the pen starting at 0 (outline pixels may reach left of it).
    int minX = 0, maxX = 0, pen = 0;
    bool any = false;
    for (const char *p = label.text(); *p; p++)
    {
        const FontGlyph &g = font->glyph(uint8_t(*p));
        if (g.width > 0)
        {
            const int left = pen + g.x, right = pen + g.x + g.width;
            minX = any && minX < left ? minX : left;
            maxX = any && maxX > right ? maxX : right;
            any = true;
        }
        pen += g.advance;
    }
    if (!any)
        return; // empty or all spaces: nothing to show
    int width = maxX - minX;
    if (width > layout.width)
        width = layout.width; // at most a screen wide: the rest isn't drawn

    const int boxLeft = label.align == Align::Left ? x : label.align == Align::Right ? x - width : x - width / 2;
    const int boxTop = y - layout.worldTop[s];
    const int col0 = floorDiv8(boxLeft), row0 = floorDiv8(boxTop);
    const int offsetX = boxLeft - col0 * 8, offsetY = boxTop - row0 * 8;
    const int cols = (offsetX + width + 7) / 8, rows = (offsetY + font->lineHeight() + 7) / 8;

    // Redraw if anything about the strip's pixels changed.
    if (d.changed || d.screen != s || d.offsetX != offsetX || d.offsetY != offsetY || d.cols != cols ||
        d.rows != rows)
    {
        if (d.screen != s)
            release(label);
        releasePalette(s, d.palette);
        d.palette = int8_t(acquirePalette(s, label.color(), label.outlineColor()));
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
        drawText(label, *font, s, offsetX - minX, d);
    }

    // The strip's cells into the map, clipped at the screen's edges.
    BgMap &map = out[Screen(s)][BgLayer::Labels];
    for (int r = 0; r < rows; r++)
        for (int c = 0; c < cols; c++)
        {
            const int row = row0 + r, col = col0 + c;
            if (row >= 0 && row < BG_ROWS && col >= 0 && col < BG_COLS)
                map.cells[row][col] = bgEntry(d.firstTile + r * cols + c, d.palette);
        }
}

void takeUploads(DisplayState &out)
{
    for (int s = 0; s < SCREEN_COUNT; s++)
    {
        ScreenText &st = screens[s];
        BgTileUpload &u = out.screens[s].labelTiles;
        u = {};
        if (st.dirtyEnd > st.dirtyFirst)
            u = {st.tiles + st.dirtyFirst * BG_TILE_BYTES, uint16_t(st.dirtyFirst), uint16_t(st.dirtyEnd - st.dirtyFirst)};
        st.dirtyFirst = BG_TILES;
        st.dirtyEnd = 0;
    }
}

void release(const Label &label)
{
    Label::Drawn &d = label.drawn;
    if (d.screen >= 0)
    {
        releasePalette(d.screen, d.palette);
        if (d.capacity > 0)
            freeTiles(d.screen, d.firstTile, d.capacity);
    }
    d = Label::Drawn{}; // changed = true: drawn afresh next time
}

int tilesUsed(Screen screen)
{
    int n = 0;
    for (int i = 1; i < BG_TILES; i++)
        n += screens[int(screen)].used[i];
    return n;
}

int palettesUsed(Screen screen)
{
    int n = 0;
    for (const PaletteSlot &p : screens[int(screen)].palettes)
        n += p.users > 0;
    return n;
}

} // namespace label_text
