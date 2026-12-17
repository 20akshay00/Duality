// Tests for DisplayEmulator (platform/pc): the PC host's copy of the DS
// sprite engine. Each test pins down one hardware rule.

#include "duality/platform/pc/ds_display/display_emulator.h"
#include "tests/check.h"

#include <vector>

namespace {

constexpr int W = DisplayEmulator::WIDTH, H = DisplayEmulator::HEIGHT;
constexpr uint16_t RED = 31, GREEN = 31 << 5, BLUE = 31 << 10, GREY = 0x2108;

struct Frame
{
    std::vector<uint32_t> top = std::vector<uint32_t>(W * H), bottom = std::vector<uint32_t>(W * H);
    uint32_t at(int x, int y) const { return top[size_t(y * W + x)]; }
    uint32_t atBottom(int x, int y) const { return bottom[size_t(y * W + x)]; }
};

// A sprite-ready engine: extended palette 0 has 1 = red, 2 = green, 3 = blue; grey backdrop.
DisplayEmulator makeEngine()
{
    DisplayEmulator e;
    const uint16_t colors[] = {RED, GREEN, BLUE};
    for (Engine s : {Engine::Main, Engine::Sub})
    {
        e.setExtPalette(s, 0, 1, colors, 3); // 8bpp sprites with palette 0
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

Frame draw(const DisplayEmulator &e, const DisplayState &d)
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

const uint32_t red = DisplayEmulator::toArgb(RED), green = DisplayEmulator::toArgb(GREEN),
               blue = DisplayEmulator::toArgb(BLUE), grey = DisplayEmulator::toArgb(GREY);

} // namespace

TEST(soft_colours_expand_5_bits_to_8)
{
    CHECK(DisplayEmulator::toArgb(0x7FFF) == 0xFFFFFFFFu);
    CHECK(DisplayEmulator::toArgb(0) == 0xFF000000u);
    CHECK(DisplayEmulator::toArgb(RED) == 0xFFFF0000u);
}

TEST(soft_plain_sprite_lands_where_oam_says)
{
    DisplayEmulator e = makeEngine();
    auto t = texture(16, 16, 1, 3, 5, 2); // red, with one green pixel at (3, 5)
    DisplayState d;
    d[Engine::Main].sprites[0] = sprite(100, 50, 16, 16, e.upload(Engine::Main, t.data(), 16, 16, SpriteFormat::Bpp8));
    d[Engine::Main].spriteCount = 1;
    Frame f = draw(e, d);

    CHECK(f.at(100, 50) == red);
    CHECK(f.at(103, 55) == green);  // texture (3, 5) at screen (100 + 3, 50 + 5)
    CHECK(f.at(115, 65) == red);    // last pixel of the 16x16
    CHECK(f.at(116, 50) == grey);   // just outside: backdrop
    CHECK(f.atBottom(100, 50) == grey); // the bottom screen has no sprites
}

TEST(soft_index_zero_is_transparent)
{
    DisplayEmulator e = makeEngine();
    auto t = texture(8, 8, 1, 2, 2, 0);
    DisplayState d;
    d[Engine::Main].sprites[0] = sprite(0, 0, 8, 8, e.upload(Engine::Main, t.data(), 8, 8, SpriteFormat::Bpp8));
    d[Engine::Main].spriteCount = 1;
    Frame f = draw(e, d);
    CHECK(f.at(2, 2) == grey);
    CHECK(f.at(1, 2) == red);
}

TEST(soft_lower_oam_index_is_on_top)
{
    DisplayEmulator e = makeEngine();
    auto r = texture(8, 8, 1), g = texture(8, 8, 2);
    DisplayState d;
    d[Engine::Main].sprites[0] = sprite(10, 10, 8, 8, e.upload(Engine::Main, g.data(), 8, 8, SpriteFormat::Bpp8));
    d[Engine::Main].sprites[1] = sprite(14, 10, 8, 8, e.upload(Engine::Main, r.data(), 8, 8, SpriteFormat::Bpp8));
    d[Engine::Main].spriteCount = 2;
    Frame f = draw(e, d);
    CHECK(f.at(15, 12) == green); // overlap: sprite 0 wins
    CHECK(f.at(20, 12) == red);   // only sprite 1 there
}

TEST(soft_coordinates_wrap_like_oam)
{
    DisplayEmulator e = makeEngine();
    auto t = texture(16, 16, 1);
    TileHandle tiles = e.upload(Engine::Main, t.data(), 16, 16, SpriteFormat::Bpp8);
    DisplayState d;
    d[Engine::Main].sprites[0] = sprite(-4, 20, 16, 16, tiles);  // x -4 = 508 in 9 bits: wraps to the left edge
    d[Engine::Main].sprites[1] = sprite(60, 250, 16, 16, tiles); // rows 256.. wrap to the top: the "ghost"
    d[Engine::Main].spriteCount = 2;
    Frame f = draw(e, d);
    CHECK(f.at(0, 20) == red && f.at(11, 20) == red && f.at(12, 20) == grey);
    CHECK(f.at(60, 0) == red && f.at(60, 9) == red && f.at(60, 10) == grey); // 250 + 16 - 256 = 10 rows
}

TEST(soft_affine_sprite_is_drawn_backwards_through_the_matrix)
{
    DisplayEmulator e = makeEngine();
    auto t = texture(16, 16, 1, 15, 0, 3); // blue pixel at the top-right corner of the texture
    DisplayState d;
    // 90 degrees clockwise on screen: the renderer's matrix is (pa, pb, pc, pd) = (0, 256, -256, 0).
    d[Engine::Main].matrices[0] = AffineMatrix{0, 256, -256, 0};
    d[Engine::Main].matrixCount = 1;
    OamEntry s = sprite(100, 50, 16, 16, e.upload(Engine::Main, t.data(), 16, 16, SpriteFormat::Bpp8));
    s.matrix = 0;
    s.doubleSize = true; // box 32x32 at (100, 50): centre (116, 66)
    d[Engine::Main].sprites[0] = s;
    d[Engine::Main].spriteCount = 1;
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
    DisplayEmulator e = makeEngine();
    auto t = texture(32, 32, 1); // 1024 bytes = 8 blocks; 128 KB holds exactly 128
    TileHandle first{}, last{};
    for (int i = 0; i < 128; i++)
        last = e.upload(Engine::Main, t.data(), 32, 32, SpriteFormat::Bpp8), first = i == 0 ? last : first;
    CHECK(e.vramBytesUsed(Engine::Main) == 128 * 1024);
    CHECK_PANICS(e.upload(Engine::Main, t.data(), 32, 32, SpriteFormat::Bpp8));
    CHECK(e.vramBytesUsed(Engine::Sub) == 0); // each screen has its own

    e.free(Engine::Main, first);
    TileHandle again = e.upload(Engine::Main, t.data(), 32, 32, SpriteFormat::Bpp8);
    CHECK(again.value == first.value); // first fit reuses the freed hole

    auto small = texture(8, 8, 1); // 64 bytes still take a whole 128-byte block
    e.free(Engine::Main, last);
    e.upload(Engine::Main, small.data(), 8, 8, SpriteFormat::Bpp8);
    CHECK(e.vramBytesUsed(Engine::Main) == 127 * 1024 + 128);
}

// A 4bpp background tile whose top row starts with pixels 1, 2 (the rest transparent).
std::vector<uint8_t> bgTile()
{
    std::vector<uint8_t> t(BG_TILE_BYTES, 0);
    t[0] = 1 | (2 << 4); // two pixels per byte, the left one in the low nibble
    return t;
}

TEST(soft_bg_layers_are_in_front_of_sprites)
{
    DisplayEmulator e = makeEngine();
    auto tile = bgTile();
    const uint16_t inks[] = {GREEN, BLUE};
    e.uploadBgTiles(Engine::Main, BgLayer::Labels, 1, tile.data(), 1);
    e.setBgPalette(Engine::Main, 3, 1, inks, 2);

    auto t = texture(8, 8, 1);
    DisplayState d;
    d[Engine::Main].sprites[0] = sprite(0, 0, 8, 8, e.upload(Engine::Main, t.data(), 8, 8, SpriteFormat::Bpp8));
    d[Engine::Main].spriteCount = 1;
    d[Engine::Main][BgLayer::Labels].cells[0][0] = bgEntry(1, 3);
    d[Engine::Main][BgLayer::Labels].cells[0][1] = bgEntry(0, 3); // tile 0: never uploaded, blank

    Frame f = draw(e, d);
    CHECK(f.at(0, 0) == green); // the layer's pixel 1, from palette 3, over the red sprite
    CHECK(f.at(1, 0) == blue);
    CHECK(f.at(2, 0) == red);   // transparent: the sprite shows through
    CHECK(f.at(8, 0) == grey);  // the blank tile: backdrop
    CHECK(f.atBottom(0, 0) == grey);

    d[Engine::Main][BgLayer::Labels].cells[0][0] = bgEntry(1, 3, true); // flipped horizontally
    f = draw(e, d);
    CHECK(f.at(7, 0) == green && f.at(6, 0) == blue && f.at(0, 0) == red);
}

TEST(soft_bg0_is_in_front_of_bg1)
{
    DisplayEmulator e = makeEngine();
    auto tile = bgTile();
    const uint16_t white = 0x7FFF;
    e.uploadBgTiles(Engine::Sub, BgLayer::Labels, 1, tile.data(), 1);
    e.uploadBgTiles(Engine::Sub, BgLayer::Debug, 5, tile.data(), 1);
    e.setBgPalette(Engine::Sub, 2, 1, &RED, 1);
    e.setBgPalette(Engine::Sub, 15, 1, &white, 1);

    DisplayState d;
    d[Engine::Sub][BgLayer::Labels].cells[3][4] = bgEntry(1, 2);
    CHECK(draw(e, d).atBottom(32, 24) == red);
    d[Engine::Sub][BgLayer::Debug].cells[3][4] = bgEntry(5, 15); // each layer has its own tiles
    CHECK(draw(e, d).atBottom(32, 24) == 0xFFFFFFFFu);

    e.setBackdrop(Engine::Sub, BLUE); // = entry 0 of background palette 0
    CHECK(draw(e, DisplayState{}).atBottom(0, 0) == blue);
}

// Alpha blending (BLDALPHA): a translucent sprite mixes with what's under it,
// min(31, (A * EVA + B * EVB) / 16) per channel, EVB = 16 - EVA.
TEST(soft_translucent_sprite_blends_with_what_is_under_it)
{
    DisplayEmulator e = makeEngine();
    auto t = texture(16, 16, 1); // red
    const TileHandle tiles = e.upload(Engine::Main, t.data(), 16, 16, SpriteFormat::Bpp8);
    DisplayState d;
    d[Engine::Main].sprites[0] = sprite(10, 10, 16, 16, tiles);
    d[Engine::Main].sprites[0].translucent = true;
    d[Engine::Main].sprites[1] = sprite(100, 10, 16, 16, tiles); // opaque
    d[Engine::Main].spriteCount = 2;
    d[Engine::Main].effects.alpha = 8;
    Frame f = draw(e, d);
    // Red (31, 0, 0) over the grey backdrop (8, 8, 8) at 8/16.
    const uint32_t mixed = DisplayEmulator::toArgb(uint16_t(((31 * 8 + 8 * 8) >> 4) | ((8 * 8 >> 4) << 5) |
                                                            ((8 * 8 >> 4) << 10)));
    CHECK(f.at(10, 10) == mixed);
    CHECK(f.at(100, 10) == red); // the opaque one isn't blended

    // A darken on the backdrop: the translucent sprite still blends (with the undarkened
    // backdrop), and the darken applies where it doesn't cover.
    d[Engine::Main].effects.effect = ColorEffect::Darken;
    d[Engine::Main].effects.targets = fx_target::BACKDROP;
    d[Engine::Main].effects.level = 16;
    f = draw(e, d);
    CHECK(f.at(10, 10) == mixed);
    CHECK(f.at(50, 50) == DisplayEmulator::toArgb(0));
}

// G11: what the shown frame uses is never rewritten or reused before the next commit.
TEST(soft_a_shown_sprite_rewritten_changes_at_the_commit)
{
    DisplayEmulator e = makeEngine();
    auto redT = texture(8, 8, 1), greenT = texture(8, 8, 2);
    DisplayState d;
    d[Engine::Main].sprites[0] = sprite(0, 0, 8, 8, e.upload(Engine::Main, redT.data(), 8, 8, SpriteFormat::Bpp8));
    d[Engine::Main].spriteCount = 1;
    e.commitFrame(d);
    CHECK(draw(e, d).at(0, 0) == red);
    e.write(Engine::Main, d[Engine::Main].sprites[0].tiles, greenT.data(), 64); // the screen still shows it
    CHECK(e.queuedWrites(Engine::Main) == 1);
    CHECK(draw(e, d).at(0, 0) == red);
    e.commitFrame(d);
    CHECK(e.queuedWrites(Engine::Main) == 0);
    CHECK(draw(e, d).at(0, 0) == green);
}

TEST(soft_a_shown_sprite_freed_is_not_reused_in_the_same_frame)
{
    DisplayEmulator e = makeEngine();
    auto t = texture(8, 8, 1);
    DisplayState d;
    const TileHandle shown = e.upload(Engine::Main, t.data(), 8, 8, SpriteFormat::Bpp8);
    d[Engine::Main].sprites[0] = sprite(0, 0, 8, 8, shown);
    d[Engine::Main].spriteCount = 1;
    e.commitFrame(d);
    e.write(Engine::Main, shown, t.data(), 64);
    e.free(Engine::Main, shown);
    CHECK(e.queuedWrites(Engine::Main) == 0); // the rewrite of a freed run is dropped
    const TileHandle next = e.upload(Engine::Main, t.data(), 8, 8, SpriteFormat::Bpp8);
    CHECK(next.value != shown.value);
    e.free(Engine::Main, next); // fresh: free at once
    e.commitFrame(DisplayState{});
    CHECK(e.upload(Engine::Main, t.data(), 8, 8, SpriteFormat::Bpp8).value == shown.value);
}

TEST(soft_no_room_beside_the_shown_art_blanks_the_screen_for_a_frame)
{
    DisplayEmulator e = makeEngine();
    const int blocks = e.spriteVramAllocator(Engine::Main).limit();
    std::vector<uint8_t> big(size_t(64 * 64), 1);
    DisplayState d;
    for (int i = 0; i < blocks / 32; i++) // 64x64 8bpp: 32 blocks each, until full
        d[Engine::Main].sprites[i] = sprite(0, 0, 64, 64, e.upload(Engine::Main, big.data(), 64, 64, SpriteFormat::Bpp8));
    d[Engine::Main].spriteCount = blocks / 32;
    e.commitFrame(d);
    e.free(Engine::Main, d[Engine::Main].sprites[0].tiles); // a scene change: the old art goes...
    const TileHandle next = e.upload(Engine::Main, big.data(), 64, 64, SpriteFormat::Bpp8); // ...the new can't wait
    CHECK(next.value == d[Engine::Main].sprites[0].tiles.value);
    CHECK(e.blanksNextFrame(Engine::Main));
    DisplayState after;
    after[Engine::Main].sprites[0] = sprite(0, 0, 64, 64, next);
    after[Engine::Main].spriteCount = 1;
    e.commitFrame(after);
    CHECK(draw(e, after).at(0, 0) == 0xFF000000u);
    e.commitFrame(after);
    CHECK(draw(e, after).at(0, 0) == red);
}
