#include "duality/render/text/keyboard_art.h"

#include "duality/core/assert.h"
#include "duality/core/hash.h"
#include "duality/render/text/font.h"

#include <algorithm>
#include <cstring>

namespace keyboard_art {

namespace {

// --- The default layout: 10 units of 3 x 2 cells per row, 5 rows, one cell of margin ----

constexpr KeyFace C(char c) { return {KeyAction::Char, c, nullptr}; }
constexpr KeyFace A(KeyAction a, const char *name) { return {a, 0, name}; }

struct KeyPlacement
{
    uint8_t column, row, width; // in key units of 3 x 2 cells
};
constexpr Key key(KeyPlacement u, KeyFace lower, KeyFace upper, KeyFace symbols)
{
    return {uint8_t(1 + 3 * u.column), uint8_t(1 + 2 * u.row), uint8_t(3 * u.width), 2, {lower, upper, symbols}};
}

constexpr const char *ROW1_LOWER = "qwertyuiop", *ROW1_UPPER = "QWERTYUIOP", *ROW1_SYM = "!@#$%^&*()";
constexpr const char *ROW2_LOWER = "asdfghjkl-", *ROW2_UPPER = "ASDFGHJKL-", *ROW2_SYM = "_=+[];:'\"/";
constexpr const char *ROW3_LOWER = "zxcvbnm.", *ROW3_UPPER = "ZXCVBNM.", *ROW3_SYM = "<>{}\\|~,";

struct DefaultKeys
{
    Key keys[MAX_KEYS];
    int count = 0;
};

constexpr DefaultKeys makeDefault()
{
    DefaultKeys d{};
    for (int i = 0; i < 10; i++)
    {
        const char digit = char(i == 9 ? '0' : '1' + i);
        d.keys[d.count++] = key({uint8_t(i), 0, 1}, C(digit), C(digit), C(digit));
    }
    for (int i = 0; i < 10; i++)
        d.keys[d.count++] = key({uint8_t(i), 1, 1}, C(ROW1_LOWER[i]), C(ROW1_UPPER[i]), C(ROW1_SYM[i]));
    for (int i = 0; i < 10; i++)
        d.keys[d.count++] = key({uint8_t(i), 2, 1}, C(ROW2_LOWER[i]), C(ROW2_UPPER[i]), C(ROW2_SYM[i]));
    d.keys[d.count++] = key({0, 3, 2}, A(KeyAction::Shift, "Shift"), A(KeyAction::Shift, "Shift"),
                            A(KeyAction::Symbols, "abc"));
    for (int i = 0; i < 8; i++)
        d.keys[d.count++] = key({uint8_t(2 + i), 3, 1}, C(ROW3_LOWER[i]), C(ROW3_UPPER[i]), C(ROW3_SYM[i]));
    d.keys[d.count++] = key({0, 4, 2}, A(KeyAction::Symbols, "?123"), A(KeyAction::Symbols, "?123"),
                            A(KeyAction::Symbols, "abc"));
    const KeyFace space = A(KeyAction::Space, "Space"), del = A(KeyAction::Backspace, "Del"),
                  ok = A(KeyAction::Enter, "OK");
    d.keys[d.count++] = key({2, 4, 5}, space, space, space);
    d.keys[d.count++] = key({7, 4, 2}, del, del, del);
    d.keys[d.count++] = key({9, 4, 1}, ok, ok, ok);
    return d;
}

constexpr DefaultKeys DEFAULT_KEYS = makeDefault();
constexpr Layout DEFAULT{DEFAULT_KEYS.keys, DEFAULT_KEYS.count, 32, 12};

// --- Drawing ---------------------------------------------------------------------------

// A key's border at pixel (x, y) of a w x h key: a 1-pixel gap all round (background),
// a darker bottom edge, the face inside. Every key uses the same rule, so its corner
// and edge cells look alike whatever its size.
uint8_t framePixel(int x, int y, int w, int h)
{
    if (x == 0 || y == 0 || x == w - 1 || y == h - 1)
        return BACK;
    return y == h - 2 ? SHADE : FACE;
}

int textWidth(const Font &font, const char *text)
{
    int w = 0;
    for (const char *p = text; *p; p++)
        w += font.glyph(uint8_t(*p)).advance;
    return w;
}

// Where a label's text starts in its key: centred (rounded down).
void textOrigin(const Font &font, const char *text, const Key &k, int &x, int &y)
{
    x = (k.cols * 8 - textWidth(font, text)) / 2;
    y = (k.rows * 8 - font.lineHeight()) / 2;
}

// Cells of the key that the text's glyph boxes touch (the boxes are conservative:
// a cell may get its own tile and still look plain, never the other way round).
uint32_t textCells(const Font &font, const char *text, const Key &k)
{
    int x0, y0;
    textOrigin(font, text, k, x0, y0);
    uint32_t mask = 0;
    int pen = x0;
    for (const char *p = text; *p; p++)
    {
        const FontGlyph &g = font.glyph(uint8_t(*p));
        // The box, clipped to the key, then the cells it spans (a few per glyph).
        const int left = std::max(pen + g.x, 0), right = std::min(pen + g.x + g.width, k.cols * 8);
        const int top = std::max(y0 + g.y, 0), bottom = std::min(y0 + g.y + g.height, k.rows * 8);
        if (g.width && g.height && left < right && top < bottom)
            for (int cy = top / 8; cy <= (bottom - 1) / 8; cy++)
                for (int cx = left / 8; cx <= (right - 1) / 8; cx++)
                    mask |= 1u << (cy * k.cols + cx);
        pen += g.advance;
    }
    return mask;
}

int columnKind(const Key &k, int c) { return c == 0 ? 0 : c == k.cols - 1 ? 2 : 1; }
int rowKind(const Key &k, int r) { return r == 0 ? 0 : r == k.rows - 1 ? 2 : 1; }

int popcount(uint32_t v)
{
    int n = 0;
    for (; v; v &= v - 1)
        n++;
    return n;
}

uint16_t mix(uint16_t rgb, int towardsWhite8) // eighths of the way to white
{
    int c[3] = {rgb & 31, (rgb >> 5) & 31, (rgb >> 10) & 31};
    for (int &v : c)
        v += (31 - v) * towardsWhite8 / 8;
    return uint16_t(c[0] | c[1] << 5 | c[2] << 10);
}

uint16_t darken(uint16_t rgb) // to 5/8
{
    return uint16_t((rgb & 31) * 5 / 8 | (((rgb >> 5) & 31) * 5 / 8) << 5 | (((rgb >> 10) & 31) * 5 / 8) << 10);
}

} // namespace

const char *Key::label(int page, char buffer[2]) const
{
    const KeyFace &f = face[page];
    if (f.action != KeyAction::Char)
        return f.name;
    buffer[0] = f.ch;
    buffer[1] = '\0';
    return buffer;
}

const Layout &defaultLayout() { return DEFAULT; }

int keyAt(const Layout &layout, int col, int row)
{
    for (int i = 0; i < layout.count; i++)
        if (layout.keys[i].contains(col, row))
            return i;
    return -1;
}

void palette(Color back, Color face, Color ink, bool highlight, uint16_t out[COLOURS])
{
    const uint16_t f = highlight ? mix(face.value, 3) : face.value;
    out[BACK - 1] = back.value;
    out[FACE - 1] = f;
    out[SHADE - 1] = highlight ? mix(darken(face.value), 3) : darken(face.value);
    out[INK - 1] = ink.value;
    out[EDGE - 1] = Color::rgb(2, 2, 3).value;
}

void plan(const Layout &layout, const Font &font, LabelTilePlan &out)
{
    DL_ASSERT(layout.count <= MAX_KEYS, "keyboard: %d keys (at most %d)", layout.count, MAX_KEYS);
    out = LabelTilePlan{};
    int next = FIRST_TEXT_TILE;
    // The labels drawn so far: a hash of the text and the key's size, to find a
    // repeat by comparing numbers (a string compare only confirms a match).
    struct DrawnLabel
    {
        uint32_t id;
        uint8_t page, key;
    };
    DrawnLabel drawn[PAGES * MAX_KEYS];
    int drawnCount = 0;
    for (int p = 0; p < PAGES; p++)
        for (int k = 0; k < layout.count; k++)
        {
            const Key &key = layout.keys[k];
            DL_ASSERT(key.cols >= 2 && key.rows >= 2 && key.cols * key.rows <= 32,
                      "keyboard: key %d is %dx%d cells (2x2 to 32 cells)", k, key.cols, key.rows);
            char buf[2];
            const char *text = key.label(p, buf);
            const uint32_t mask = textCells(font, text, key);
            out.textCells[p][k] = mask;
            if (!mask)
                continue;
            // The same label on a key of the same size, earlier: the same tiles.
            const uint32_t id = core::hashName(text) ^ (uint32_t(key.cols) << 24) ^ (uint32_t(key.rows) << 16);
            bool reused = false;
            for (int i = 0; i < drawnCount && !reused; i++)
            {
                const DrawnLabel &d = drawn[i];
                const Key &other = layout.keys[d.key];
                char obuf[2];
                if (d.id == id && other.cols == key.cols && other.rows == key.rows &&
                    std::strcmp(other.label(d.page, obuf), text) == 0)
                {
                    out.firstTextTile[p][k] = out.firstTextTile[d.page][d.key];
                    reused = true;
                }
            }
            if (!reused)
            {
                out.firstTextTile[p][k] = uint16_t(next);
                out.drawsText[p][k] = true;
                next += popcount(mask);
                drawn[drawnCount++] = {id, uint8_t(p), uint8_t(k)};
            }
        }
    out.tileCount = next - 1;
}

int tileAt(const Layout &layout, const LabelTilePlan &plan, int page, int col, int row)
{
    const int k = keyAt(layout, col, row);
    if (k < 0)
        return BACK_TILE;
    const Key &key = layout.keys[k];
    const int c = col - key.col, r = row - key.row, bit = r * key.cols + c;
    const uint32_t mask = plan.textCells[page][k];
    if (mask & (1u << bit))
        return plan.firstTextTile[page][k] + popcount(mask & ((1u << bit) - 1));
    return FIRST_FRAME_TILE + rowKind(key, r) * 3 + columnKind(key, c);
}

void draw(const Layout &layout, const Font &font, const LabelTilePlan &plan, TileSink sink, void *context)
{
    // The shared tiles: the background, then the 9 border pieces, drawn from a 3 x 3-cell key.
    static uint8_t tiles[32 * 64]; // main RAM, not the stack (DTCM): the DS copies it to VRAM by DMA
    std::memset(tiles, BACK, 64);
    for (int rk = 0; rk < 3; rk++)
        for (int ck = 0; ck < 3; ck++)
        {
            uint8_t *t = tiles + (1 + rk * 3 + ck) * 64;
            for (int y = 0; y < 8; y++)
                for (int x = 0; x < 8; x++)
                    t[y * 8 + x] = framePixel(ck * 8 + x, rk * 8 + y, 24, 24);
        }
    sink(context, BACK_TILE, tiles, 10);

    // Each distinct label: its text cells, in cell order.
    for (int p = 0; p < PAGES; p++)
        for (int k = 0; k < layout.count; k++)
        {
            if (!plan.drawsText[p][k])
                continue;
            const Key &key = layout.keys[k];
            char buf[2];
            const char *text = key.label(p, buf);
            int x0, y0;
            textOrigin(font, text, key, x0, y0);
            const int w = key.cols * 8, h = key.rows * 8;

            // The whole key once (at most 32 cells): its border, then each glyph's
            // pixels blitted over it (ink over a neighbour's outline). Asking every
            // glyph about every pixel instead took 44 ms for the default keyboard.
            static uint8_t keyPixels[32 * 64];
            for (int y = 0; y < h; y++) // framePixel's rule, a row at a time
            {
                uint8_t *row = keyPixels + y * w;
                const bool gapRow = y == 0 || y == h - 1;
                std::memset(row, gapRow ? BACK : y == h - 2 ? SHADE : FACE, size_t(w));
                row[0] = row[w - 1] = BACK;
            }
            int pen = x0;
            for (const char *c = text; *c; c++)
            {
                const FontGlyph &g = font.glyph(uint8_t(*c));
                for (int gy = 0; gy < g.height; gy++)
                {
                    const int y = y0 + g.y + gy;
                    if (y < 0 || y >= h)
                        continue;
                    const uint8_t *bits = font.imageRow(g, gy); // 4 pixels per byte, the first in the low bits
                    uint8_t *row = keyPixels + y * w;
                    for (int gx = 0; gx < g.width; gx++)
                    {
                        const int v = (bits[gx >> 2] >> ((gx & 3) * 2)) & 3, x = pen + g.x + gx;
                        if (!v || x < 0 || x >= w)
                            continue;
                        if (v == Font::INK)
                            row[x] = INK;
                        else if (row[x] != INK)
                            row[x] = EDGE;
                    }
                }
                pen += g.advance;
            }

            int n = 0;
            for (int bit = 0; bit < key.cols * key.rows; bit++)
            {
                if (!(plan.textCells[p][k] & (1u << bit)))
                    continue;
                const int cx = (bit % key.cols) * 8, cy = (bit / key.cols) * 8;
                uint8_t *t = tiles + n * 64;
                for (int y = 0; y < 8; y++)
                    for (int x = 0; x < 8; x++)
                        t[y * 8 + x] = keyPixels[(cy + y) * w + cx + x];
                n++;
            }
            sink(context, plan.firstTextTile[p][k], tiles, n);
        }
}

} // namespace keyboard_art
