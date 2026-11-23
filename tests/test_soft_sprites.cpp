// Tests for SoftSpriteEngine (platform/pc): the PC host's copy of the DS
// sprite engine. Each test pins down one hardware rule.

#include "duality/platform/pc/soft_sprite_engine.h"
#include "tests/check.h"

#include <vector>

namespace {

constexpr int W = SoftSpriteEngine::WIDTH, H = SoftSpriteEngine::HEIGHT;
constexpr uint16_t RED = 31, GREEN = 31 << 5, BLUE = 31 << 10, GREY = 0x2108;

struct Frame
{
    std::vector<uint32_t> top = std::vector<uint32_t>(W * H), bottom = std::vector<uint32_t>(W * H);
    uint32_t at(int x, int y) const { return top[size_t(y * W + x)]; }
    uint32_t atBottom(int x, int y) const { return bottom[size_t(y * W + x)]; }
};

// A sprite-ready engine: palette 1 = red, 2 = green, 3 = blue; grey backdrop.
SoftSpriteEngine makeEngine()
{
    SoftSpriteEngine e;
    const uint16_t colors[] = {RED, GREEN, BLUE};
    for (Screen s : {Screen::Top, Screen::Bottom})
    {
        e.setPalette(s, 1, colors, 3);
        e.setBackdrop(s, GREY);
    }
    return e;
}

// A w x h texture in tile order, every pixel `index`, except pixel (px, py) = `mark`.
std::vector<uint8_t> texture(int w, int h, uint8_t index, int px = -1, int py = -1, uint8_t mark = 0)
{
    std::vector<uint8_t> t(size_t(w * h), index);
    if (px >= 0)
        t[size_t(((py / 8) * (w / 8) + px / 8) * 64 + (py % 8) * 8 + px % 8)] = mark;
    return t;
}

Frame draw(const SoftSpriteEngine &e, const DisplayState &d)
{
    Frame f;
    e.render(d, f.top.data(), f.bottom.data());
    return f;
}

OamEntry sprite(int x, int y, int w, int h, TileHandle tiles)
{
    OamEntry s;
    s.x = int16_t(x);
    s.y = int16_t(y);
    s.width = uint8_t(w);
    s.height = uint8_t(h);
    s.tiles = tiles;
    return s;
}

const uint32_t red = SoftSpriteEngine::toArgb(RED), green = SoftSpriteEngine::toArgb(GREEN),
               blue = SoftSpriteEngine::toArgb(BLUE), grey = SoftSpriteEngine::toArgb(GREY);

} // namespace

TEST(soft_colours_expand_5_bits_to_8)
{
    CHECK(SoftSpriteEngine::toArgb(0x7FFF) == 0xFFFFFFFFu);
    CHECK(SoftSpriteEngine::toArgb(0) == 0xFF000000u);
    CHECK(SoftSpriteEngine::toArgb(RED) == 0xFFFF0000u);
}

TEST(soft_plain_sprite_lands_where_oam_says)
{
    SoftSpriteEngine e = makeEngine();
    auto t = texture(16, 16, 1, 3, 5, 2); // red, with one green pixel at (3, 5)
    DisplayState d;
    d[Screen::Top].sprites[0] = sprite(100, 50, 16, 16, e.upload(Screen::Top, t.data(), 16, 16));
    d[Screen::Top].spriteCount = 1;
    Frame f = draw(e, d);

    CHECK(f.at(100, 50) == red);
    CHECK(f.at(103, 55) == green);  // texture (3, 5) at screen (100 + 3, 50 + 5)
    CHECK(f.at(115, 65) == red);    // last pixel of the 16x16
    CHECK(f.at(116, 50) == grey);   // just outside: backdrop
    CHECK(f.atBottom(100, 50) == grey); // the bottom screen has no sprites
}

TEST(soft_index_zero_is_transparent)
{
    SoftSpriteEngine e = makeEngine();
    auto t = texture(8, 8, 1, 2, 2, 0);
    DisplayState d;
    d[Screen::Top].sprites[0] = sprite(0, 0, 8, 8, e.upload(Screen::Top, t.data(), 8, 8));
    d[Screen::Top].spriteCount = 1;
    Frame f = draw(e, d);
    CHECK(f.at(2, 2) == grey);
    CHECK(f.at(1, 2) == red);
}

TEST(soft_lower_oam_index_is_on_top)
{
    SoftSpriteEngine e = makeEngine();
    auto r = texture(8, 8, 1), g = texture(8, 8, 2);
    DisplayState d;
    d[Screen::Top].sprites[0] = sprite(10, 10, 8, 8, e.upload(Screen::Top, g.data(), 8, 8));
    d[Screen::Top].sprites[1] = sprite(14, 10, 8, 8, e.upload(Screen::Top, r.data(), 8, 8));
    d[Screen::Top].spriteCount = 2;
    Frame f = draw(e, d);
    CHECK(f.at(15, 12) == green); // overlap: sprite 0 wins
    CHECK(f.at(20, 12) == red);   // only sprite 1 there
}

TEST(soft_coordinates_wrap_like_oam)
{
    SoftSpriteEngine e = makeEngine();
    auto t = texture(16, 16, 1);
    TileHandle tiles = e.upload(Screen::Top, t.data(), 16, 16);
    DisplayState d;
    d[Screen::Top].sprites[0] = sprite(-4, 20, 16, 16, tiles);  // x -4 = 508 in 9 bits: wraps to the left edge
    d[Screen::Top].sprites[1] = sprite(60, 250, 16, 16, tiles); // rows 256.. wrap to the top: the "ghost"
    d[Screen::Top].spriteCount = 2;
    Frame f = draw(e, d);
    CHECK(f.at(0, 20) == red && f.at(11, 20) == red && f.at(12, 20) == grey);
    CHECK(f.at(60, 0) == red && f.at(60, 9) == red && f.at(60, 10) == grey); // 250 + 16 - 256 = 10 rows
}

TEST(soft_affine_sprite_is_drawn_backwards_through_the_matrix)
{
    SoftSpriteEngine e = makeEngine();
    auto t = texture(16, 16, 1, 15, 0, 3); // blue pixel at the top-right corner of the texture
    DisplayState d;
    // 90 degrees clockwise on screen: the renderer's matrix is (pa, pb, pc, pd) = (0, 256, -256, 0).
    d[Screen::Top].matrices[0] = AffineMatrix{0, 256, -256, 0};
    d[Screen::Top].matrixCount = 1;
    OamEntry s = sprite(100, 50, 16, 16, e.upload(Screen::Top, t.data(), 16, 16));
    s.matrix = 0;
    s.doubleSize = true; // box 32x32 at (100, 50): centre (116, 66)
    d[Screen::Top].sprites[0] = s;
    d[Screen::Top].spriteCount = 1;
    Frame f = draw(e, d);

    // tx = ((0*dx + 256*dy) >> 8) + 8 = dy + 8 and ty = ((-256*dx) >> 8) + 8 = 8 - dx, so the blue
    // texture pixel (15, 0) is drawn at dx = 8, dy = 7: right and down of the centre. The
    // texture's top-right corner has turned clockwise to the bottom-right.
    CHECK(f.at(116 + 8, 66 + 7) == blue);
    CHECK(f.at(116, 66) == red);         // centre
    CHECK(f.at(116 - 9, 66) == grey);    // beyond the rotated 16x16
    CHECK(f.at(100, 50) == grey);        // box corner: outside the texture
}

TEST(soft_vram_fills_like_the_ds)
{
    SoftSpriteEngine e = makeEngine();
    auto t = texture(32, 32, 1); // 1024 bytes = 8 blocks; 128 KB holds exactly 128
    TileHandle first{}, last{};
    for (int i = 0; i < 128; i++)
        last = e.upload(Screen::Top, t.data(), 32, 32), first = i == 0 ? last : first;
    CHECK(e.vramBytesUsed(Screen::Top) == 128 * 1024);
    CHECK_PANICS(e.upload(Screen::Top, t.data(), 32, 32));
    CHECK(e.vramBytesUsed(Screen::Bottom) == 0); // each screen has its own

    e.free(Screen::Top, first);
    TileHandle again = e.upload(Screen::Top, t.data(), 32, 32);
    CHECK(again.value == first.value); // first fit reuses the freed hole

    auto small = texture(8, 8, 1); // 64 bytes still take a whole 128-byte block
    e.free(Screen::Top, last);
    e.upload(Screen::Top, small.data(), 8, 8);
    CHECK(e.vramBytesUsed(Screen::Top) == 127 * 1024 + 128);
}

TEST(soft_text_is_behind_sprites)
{
    SoftSpriteEngine e = makeEngine();
    e.print(0, 0, "H"); // 'H' in font8x8 has its left column set in the top row
    Frame plain = draw(e, DisplayState{});
    CHECK(plain.atBottom(0, 0) == 0xFFFFFFFFu);
    CHECK(plain.at(0, 0) == grey); // text only on the bottom screen

    auto t = texture(8, 8, 1);
    DisplayState d;
    d[Screen::Bottom].sprites[0] = sprite(0, 0, 8, 8, e.upload(Screen::Bottom, t.data(), 8, 8));
    d[Screen::Bottom].spriteCount = 1;
    CHECK(draw(e, d).atBottom(0, 0) == red);

    e.print(0, 30, "abc"); // wraps: 'c' goes to row 1, column 0
    e.clearText();
    CHECK(draw(e, DisplayState{}).atBottom(0, 0) == grey);
}
