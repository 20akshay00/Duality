#include "duality/render/text/label_text.h"

#include "duality/core/assert.h"
#include "duality/core/debug.h"
#include "duality/core/math/scalar/scalar.h"
#include "duality/core/memory/engine_limits.h"
#include "duality/platform/platform.h"
#include "duality/render/text/font.h"
#include "duality/render/text/markup_codes.h"

#include <array>
#include <cstring>

namespace {

constexpr int MARKUP_INKS = DL_MARKUP_COLORS; // palette entries 4.. (render/textures/bitmap_palette.h)

struct PaletteSlot
{
    Color ink, edge;
    uint16_t markup[MARKUP_INKS > 0 ? MARKUP_INKS : 1] = {}; // rgb15, after the screen's tint is applied
    uint8_t markupCount = 0;
    int users = 0;

    bool holds(Color i, Color e, const uint16_t *m, int n) const
    {
        if (ink != i || edge != e || markupCount != n)
            return false;
        for (int k = 0; k < n; k++)
            if (markup[k] != m[k])
                return false;
        return true;
    }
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

// A label palette's colours, through the screen's tint: entries 2 (Font::EDGE), 3 (Font::INK) and
// from 4 the markup colours.
void uploadPalette(int s, int slot)
{
    const PaletteSlot &p = screens[s].palettes[slot];
    uint16_t colors[2 + text_lines::MAX_INKS] = {tints[s].tint(p.edge.value), tints[s].tint(p.ink.value)};
    for (int k = 0; k < p.markupCount; k++)
        colors[2 + k] = tints[s].tint(p.markup[k]);
    platform::setBgPalette(Engine(s), slot, Font::EDGE, colors, 2 + p.markupCount);
}

int acquirePalette(int s, Color ink, Color edge, const uint16_t *markup = nullptr, int markupCount = 0)
{
    ScreenLabelTiles &st = screens[s];
    int free = -1;
    for (int i = 0; i < label_text::PALETTES; i++)
    {
        PaletteSlot &p = st.palettes[i];
        if (p.users > 0 && p.holds(ink, edge, markup, markupCount))
        {
            p.users++;
            return i;
        }
        if (p.users == 0 && free < 0)
            free = i;
    }
    DL_ASSERT(free >= 0, "labels: more than %d colour sets on the %s screen", label_text::PALETTES, screenName(s));
    PaletteSlot &p = st.palettes[free];
    p = PaletteSlot{};
    p.ink = ink;
    p.edge = edge;
    p.markupCount = uint8_t(markupCount);
    for (int k = 0; k < markupCount; k++)
        p.markup[k] = markup[k];
    p.users = 1;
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
            const int py = d.offsetY + g.y + y; // within the strip: offsetY >= rise, rows cover the drop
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

void markDirty(ScreenLabelTiles &st, int first, int end)
{
    if (first < st.dirtyFirst)
        st.dirtyFirst = first;
    if (end > st.dirtyEnd)
        st.dirtyEnd = end;
}

// One 8-pixel slice of a glyph row (4 bits per pixel, values 0, EDGE, INK) into a tile row word,
// with its ink drawn as palette entry `ink`: ink replaces what is there, the edge (outline or
// shadow) fills only empty pixels, so a letter's outline never covers its neighbour's ink.
inline uint32_t putSlice(uint32_t dest, uint32_t inkBits, uint32_t edgeBits, uint32_t inkValue)
{
    uint32_t used = dest | (dest >> 1) | (dest >> 2) | (dest >> 3);
    used = (used & 0x11111111u) * 0xFu;
    return (dest & ~(inkBits * 0xFu)) | (inkBits * inkValue) | (edgeBits * uint32_t(Font::EDGE) & ~used);
}

// Lines into their strip. Only the tile rows drawn into are marked for upload, so a reveal copies a
// line's rows, not the whole box.
void drawRich(const char *text, const Font &font, int s, const label_text::TileStrip &d,
              const text_lines::TextLines &lines, int from, int to)
{
    ScreenLabelTiles &st = screens[s];
    const label_text::DrawnRows drawn =
        label_text::drawLines(text, font, lines, st.tiles + d.firstTile * WORDS_PER_TILE, d.cols, d.rows,
                              d.offsetX - lines.minX, d.offsetY, from, to);
    if (drawn.end > drawn.first)
        markDirty(st, d.firstTile + drawn.first * d.cols, d.firstTile + drawn.end * d.cols);
}

// Which screen a y in world pixels falls on; -1 for the gap or off the screens.
int screenAt(int y, const ScreenLayout &layout)
{
    for (int i = 0; i < ENGINE_COUNT; i++)
        if (y >= layout.worldTop[i] && y < layout.worldTop[i] + layout.height)
            return i;
    return -1;
}

// The strip's cells into the map, clipped at the screen's edges.
void writeCells(const label_text::TileStrip &d, int col0, int row0, BgMap &map)
{
    for (int r = 0; r < d.rows; r++)
    {
        const int row = row0 + r;
        if (row < 0 || row >= BG_ROWS)
            continue;
        for (int c = 0; c < d.cols; c++)
        {
            const int col = col0 + c;
            if (col >= 0 && col < BG_COLS)
                map.cells[row][col] = bgEntry(d.firstTile + r * d.cols + c, d.palette);
        }
    }
}

// The strip holds `count` tiles on screen s afterwards: taken again only if it has fewer.
void reserveStrip(label_text::TileStrip &d, int s, int count)
{
    if (d.screen != s && d.screen >= 0)
    {
        const label_text::TileStrip measured = d; // the text didn't change: its measurements hold
        label_text::release(d);
        d.changed = measured.changed;
        d.minX = measured.minX;
        d.width = measured.width;
        d.rise = measured.rise;
        d.drop = measured.drop;
        d.lineCount = measured.lineCount;
        d.breaks = measured.breaks;
        d.laidWidth = measured.laidWidth;
        d.laidAlign = measured.laidAlign;
        d.cutLogged = measured.cutLogged;
    }
    if (d.capacity < count)
    {
        if (d.capacity > 0)
            freeTiles(s, d.firstTile, d.capacity);
        d.firstTile = uint16_t(allocTiles(s, count));
        d.capacity = uint16_t(count);
    }
    d.screen = int8_t(s);
}

// A text of several lines: a RichTextLabel's, or a Label's that wraps or has line breaks. A Label's
// layout isn't kept (it would double the node's size): it is worked out again when the strip is redrawn.
bool updateLines(const label_text::TextBox &box, const Font &font, int s, label_text::TileStrip &d,
                 const ScreenLayout &layout, DisplayState &out)
{
    text_lines::TextLines unkept;
    text_lines::TextLines &lines = box.lines ? *box.lines : unkept;
    const auto layOut = [&] {
        text_lines::layOut(box.text, font, box.wrapWidth, box.align, box.lineSpacing,
                           box.lines ? MARKUP_INKS : text_lines::IGNORE_INKS, lines, box.name);
    };
    const bool relaid = d.changed;
    if (relaid)
    {
        layOut();
        d.minX = lines.minX;
        d.width = lines.width;
        d.lineCount = lines.count;
        d.laidWidth = int16_t(box.wrapWidth);
        d.laidAlign = box.align;
        if (lines.cut && !d.cutLogged)
        {
            debug::log("label '%s': its text has more than %d lines; the rest isn't shown", box.name,
                       text_lines::MAX_LINES);
            d.cutLogged = true;
        }
        label_text::measureOverhang(box.text, font, d.rise, d.drop); // every line's glyphs: a little more room than the first and last need
    }
    if (d.width == 0)
    {
        d.changed = false;
        return false; // empty or all spaces: nothing to show
    }
    const int width = d.width < layout.width ? d.width : layout.width;
    const int boxLeft = box.x + d.minX, boxTop = box.y - layout.worldTop[s];
    const int col0 = floorDiv(boxLeft, 8), row0 = floorDiv(boxTop - d.rise, 8);
    const int offsetX = boxLeft - col0 * 8, offsetY = boxTop - row0 * 8; // >= rise: room above the first line
    const int height = (d.lineCount - 1) * (font.lineHeight() + box.lineSpacing) + font.lineHeight() + d.drop;
    const int cols = (offsetX + width + 7) / 8, rows = (offsetY + height + 7) / 8;
    const int visible = box.visibleCount < 0 ? 0x7FFF : box.visibleCount;

    const bool redraw = relaid || d.screen != s || d.offsetX != offsetX || d.offsetY != offsetY || d.cols != cols ||
                        d.rows != rows || visible < d.drawnCount;
    if (redraw)
    {
        reserveStrip(d, s, cols * rows);
        d.cols = uint8_t(cols);
        d.rows = uint8_t(rows);
        d.offsetX = int8_t(offsetX);
        d.offsetY = int8_t(offsetY);
        d.changed = false;
        if (!relaid && !box.lines)
            layOut();
        ScreenLabelTiles &st = screens[s];
        std::memset(st.tiles + d.firstTile * WORDS_PER_TILE, 0, size_t(cols * rows * BG_TILE_BYTES));
        markDirty(st, d.firstTile, d.firstTile + cols * rows);
        drawRich(box.text, font, s, d, lines, 0, visible);
        d.drawnCount = uint16_t(visible);
    }
    else if (visible > d.drawnCount) // a reveal: only the new characters
    {
        drawRich(box.text, font, s, d, lines, d.drawnCount, visible);
        d.drawnCount = uint16_t(visible);
    }

    uint16_t markup[text_lines::MAX_INKS];
    for (int k = 0; k < lines.inkCount; k++)
        markup[k] = box.markupTint.tint(lines.inks[k]);
    const ScreenLabelTiles &st = screens[s];
    if (d.palette < 0 || !st.palettes[d.palette].holds(Color(box.ink.value), Color(box.edge.value), markup,
                                                       lines.inkCount))
    {
        const int8_t old = d.palette;
        d.palette = int8_t(acquirePalette(s, Color(box.ink.value), Color(box.edge.value), markup, lines.inkCount));
        releasePalette(s, old);
    }
    writeCells(d, col0, row0, out[Engine(s)][BgLayer::Labels]);
    return redraw;
}

} // namespace

namespace label_text {

// How far the text's glyphs reach above the line's top and below its bottom (accents on
// capitals, cedillas: the font's line height covers ASCII only). Markup codes are skipped.
void measureOverhang(const char *text, const Font &font, int8_t &riseOut, int8_t &dropOut)
{
    int rise = 0, drop = 0;
    for (const char *p = text; *p;)
    {
        if (const int n = markup::codeLength(p))
        {
            p += n;
            continue;
        }
        const FontGlyph &g = font.glyph(uint8_t(*p++));
        if (g.height == 0)
            continue;
        if (-g.y > rise)
            rise = -g.y;
        if (g.y + g.height - font.lineHeight() > drop)
            drop = g.y + g.height - font.lineHeight();
    }
    riseOut = int8_t(rise);
    dropOut = int8_t(drop);
}

// Line by line, each character in its markup colour.
DrawnRows drawLines(const char *text, const Font &font, const text_lines::TextLines &lines, uint32_t *tiles, int cols,
                    int rows, int penX, int top, int from, int to)
{
    int shown = 0, inkValue = Font::INK, firstRow = rows, endRow = 0;
    for (int l = 0; l < lines.count && shown < to; l++)
    {
        const int end = l + 1 < lines.count ? lines.start[l + 1] : lines.end;
        const int lineTop = top + l * lines.lineHeight;
        int pen = penX + lines.penX[l];
        for (int i = lines.start[l]; i < end && text[i] && shown < to; i++)
        {
            const char c = text[i];
            if (const int n = markup::codeLength(text + i))
            {
                if (c == markup::COLOR)
                {
                    const int k = text_lines::inkIndex(lines, markup::colorOf(text + i));
                    inkValue = k >= 0 ? 4 + k : Font::INK; // a Label's layout has no colours
                }
                else if (c == markup::COLOR_END)
                    inkValue = Font::INK;
                i += n - 1;
                continue;
            }
            if (c == '\n')
                break;
            const FontGlyph &g = font.glyph(uint8_t(c));
            if (shown++ >= from && g.width > 0)
            {
                const int left = pen + g.x, bytesPerRow = (g.width + 3) / 4;
                for (int y = 0; y < g.height; y++)
                {
                    const int py = lineTop + g.y + y;
                    if (py < 0 || py >= rows * 8)
                        continue;
                    uint32_t *row = tiles + (py / 8) * cols * WORDS_PER_TILE + py % 8;
                    const uint8_t *src = font.imageRow(g, y);
                    for (int b = 0; b < bytesPerRow; b += 2)
                    {
                        uint32_t w = EXPAND[src[b]];
                        if (b + 1 < bytesPerRow)
                            w |= uint32_t(EXPAND[src[b + 1]]) << 16;
                        if (w == 0)
                            continue;
                        const uint32_t ink = w & (w >> 1) & 0x11111111u;     // nibbles of 3
                        const uint32_t edge = (w >> 1) & ~w & 0x11111111u;   // nibbles of 2
                        const int x = left + b * 4, col = x / 8, shift = (x % 8) * 4;
                        if (x < 0)
                            continue;
                        if (col < cols)
                            row[col * WORDS_PER_TILE] = putSlice(row[col * WORDS_PER_TILE], ink << shift, edge << shift,
                                                                 uint32_t(inkValue));
                        if (shift != 0 && col + 1 < cols)
                            row[(col + 1) * WORDS_PER_TILE] = putSlice(row[(col + 1) * WORDS_PER_TILE],
                                                                       ink >> (32 - shift), edge >> (32 - shift),
                                                                       uint32_t(inkValue));
                    }
                    firstRow = py / 8 < firstRow ? py / 8 : firstRow;
                    endRow = py / 8 + 1 > endRow ? py / 8 + 1 : endRow;
                }
            }
            pen += g.advance;
        }
    }
    return {firstRow, endRow};
}

bool update(const TextBox &box, TileStrip &d, const ScreenLayout &layout, DisplayState &out)
{
    if (!box.visible)
        return false; // keeps its strip, ready to reappear

    const Font *font = box.font ? box.font : Font::find(Font::DEFAULT_NAME);
    DL_ASSERT(font, "label '%s': no font, and the default font '%s' isn't in this build", box.name,
              Font::DEFAULT_NAME);

    // Which screen: the one the text's y falls on.
    const int x = box.x, y = box.y;
    const int s = screenAt(y, layout);
    if (s < 0)
        return false; // in the gap or off the screens
    if (d.laidWidth != box.wrapWidth || (d.laidAlign != box.align && (box.lines || box.wrapWidth > 0 || d.breaks)))
        d.changed = true; // the lines break or sit elsewhere
    if (d.changed)
        d.breaks = std::strchr(box.text, '\n') != nullptr;
    if (box.lines || box.wrapWidth > 0 || d.breaks)
        return updateLines(box, *font, s, d, layout, out);

    if (d.changed) // new text or font: measure again (otherwise the last measurement holds)
    {
        d.laidWidth = 0;
        d.lineCount = 1;
        measure(box.text, *font, d);
        measureOverhang(box.text, *font, d.rise, d.drop);
    }
    if (d.width == 0)
        return false; // empty or all spaces: nothing to show
    const int width = d.width < layout.width ? d.width : layout.width; // at most a screen: the rest isn't drawn

    const int boxLeft = box.align == Align::Left ? x : box.align == Align::Right ? x - width : x - width / 2;
    const int boxTop = y - layout.worldTop[s];
    const int col0 = floorDiv(boxLeft, 8), row0 = floorDiv(boxTop - d.rise, 8);
    const int offsetX = boxLeft - col0 * 8, offsetY = boxTop - row0 * 8; // >= rise: room above the line
    const int cols = (offsetX + width + 7) / 8, rows = (offsetY + font->lineHeight() + d.drop + 7) / 8;

    // Redraw if anything about the strip's pixels changed.
    const bool redraw = d.changed || d.screen != s || d.offsetX != offsetX || d.offsetY != offsetY ||
                        d.cols != cols || d.rows != rows;
    if (redraw)
    {
        reserveStrip(d, s, cols * rows);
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
    writeCells(d, col0, row0, out[Engine(s)][BgLayer::Labels]);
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
