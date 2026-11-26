// Screen effects (step 8a, docs/transitions.html): the screen:: API, the renderer
// passing it on, and the PC host's display emulator applying it with the DS's formulas.

#include "duality/platform/pc/display_emulator.h"
#include "duality/nodes/tree/renderer.h"
#include "duality/render/screen_effects.h"
#include "duality/nodes/2d/node2d.h"
#include "duality/nodes/tree/scene_tree.h"
#include "tests/check.h"
#include "tests/host_platform.h"

#include <vector>

namespace {

constexpr int W = DisplayEmulator::WIDTH, H = DisplayEmulator::HEIGHT;
constexpr uint16_t RED = 31, GREEN = 31 << 5, BLUE = 31 << 10, GREY = 8 | (8 << 5) | (8 << 10);
const uint32_t red = DisplayEmulator::toArgb(RED), green = DisplayEmulator::toArgb(GREEN),
               blue = DisplayEmulator::toArgb(BLUE), grey = DisplayEmulator::toArgb(GREY);

struct Frame
{
    std::vector<uint32_t> top = std::vector<uint32_t>(W * H), bottom = std::vector<uint32_t>(W * H);
    uint32_t at(int x, int y) const { return top[size_t(y * W + x)]; }
    uint32_t atBottom(int x, int y) const { return bottom[size_t(y * W + x)]; }
};

Frame draw(const DisplayEmulator &e, const DisplayState &d)
{
    Frame f;
    e.render(d, f.top.data(), f.bottom.data());
    return f;
}

// Grey backdrop; an 8x8 red sprite at (x, 0) on the top screen; label cell (row 0,
// col 2) on the top screen whose first two pixels are green, blue (x 16, 17).
struct Setup
{
    DisplayEmulator e;
    DisplayState d;
    explicit Setup(int spriteX = 0)
    {
        const uint16_t sprite[] = {RED}, inks[] = {GREEN, BLUE};
        for (Screen s : {Screen::Top, Screen::Bottom})
        {
            e.setBackdrop(s, GREY);
            e.setExtPalette(s, 0, 1, sprite, 1);
            e.setBgPalette(s, 3, 1, inks, 2);
        }
        std::vector<uint8_t> tex(64, 1), tile(BG_TILE_BYTES, 0);
        tile[0] = 1 | (2 << 4); // two pixels per byte, the left one low
        e.uploadBgTiles(Screen::Top, BgLayer::Labels, 1, tile.data(), 1);
        e.uploadBgTiles(Screen::Bottom, BgLayer::Debug, 1, tile.data(), 1);
        OamEntry &o = d[Screen::Top].sprites[0];
        o.x = int16_t(spriteX);
        o.width = o.height = 8;
        o.tiles = e.upload(Screen::Top, tex.data(), 8, 8, SpriteFormat::Bpp8);
        d[Screen::Top].spriteCount = 1;
        d[Screen::Top][BgLayer::Labels].cells[0][2] = bgEntry(1, 3);
    }
};

uint32_t grey8(int v) { return 0xFF000000u | uint32_t(v) << 16 | uint32_t(v) << 8 | uint32_t(v); }
uint32_t rgb5(int r, int g, int b) { return DisplayEmulator::toArgb(uint16_t(r | (g << 5) | (b << 10))); }

} // namespace

TEST(soft_brightness_fades_the_whole_screen)
{
    Setup s;
    s.d[Screen::Top].effects.brightness = -16;
    Frame f = draw(s.e, s.d);
    CHECK(f.at(0, 0) == grey8(0) && f.at(16, 0) == grey8(0) && f.at(100, 100) == grey8(0)); // sprite, label, backdrop
    CHECK(f.atBottom(0, 0) == grey); // the other screen: its own register

    s.d[Screen::Top].effects.brightness = 16;
    CHECK(draw(s.e, s.d).at(100, 100) == grey8(255));

    // Half way down, on 6 bits: grey 8 -> 16, 16 - 16 * 8 / 16 = 8 -> 8 bits (8 << 2) | (8 >> 4) = 32.
    s.d[Screen::Top].effects.brightness = -8;
    CHECK(draw(s.e, s.d).at(100, 100) == grey8(32));
    // Half way up: 16 + (63 - 16) * 8 / 16 = 39 -> (39 << 2) | (39 >> 4) = 158.
    s.d[Screen::Top].effects.brightness = 8;
    CHECK(draw(s.e, s.d).at(100, 100) == grey8(158));
}

TEST(soft_dim_darkens_only_its_targets)
{
    Setup s;
    ScreenEffects &fx = s.d[Screen::Top].effects;
    fx.effect = ColorEffect::Darken;
    fx.level = 8;
    fx.targets = fx_target::OBJ | fx_target::BACKDROP; // not BG1: the label stays bright
    Frame f = draw(s.e, s.d);
    CHECK(f.at(0, 0) == rgb5(31 - (31 * 8 >> 4), 0, 0)); // the sprite: 31 - 15 = 16
    CHECK(f.at(100, 100) == rgb5(4, 4, 4));              // the backdrop: 8 - 4
    CHECK(f.at(16, 0) == green && f.at(17, 0) == blue);  // the label
    CHECK(f.atBottom(0, 0) == grey);

    fx.effect = ColorEffect::Brighten;
    fx.level = 16;
    f = draw(s.e, s.d);
    CHECK(f.at(0, 0) == rgb5(31, 31, 31) && f.at(100, 100) == rgb5(31, 31, 31) && f.at(16, 0) == green);

    fx.level = 0; // level 0: no change
    CHECK(draw(s.e, s.d).at(0, 0) == red);
}

TEST(soft_dim_and_brightness_combine)
{
    Setup s;
    ScreenEffects &fx = s.d[Screen::Top].effects;
    fx.effect = ColorEffect::Darken;
    fx.level = 16;
    fx.targets = fx_target::BACKDROP;
    fx.brightness = 16; // after the colour effect: black, then up to white
    CHECK(draw(s.e, s.d).at(100, 100) == grey8(255));
    fx.brightness = -16;
    CHECK(draw(s.e, s.d).at(16, 0) == grey8(0)); // the label too: master brightness covers everything
}

TEST(soft_mosaic_repeats_each_blocks_first_pixel)
{
    Setup s(1); // the sprite at x 1..8
    s.d[Screen::Top].effects.mosaic = 2;
    s.d[Screen::Bottom].effects.mosaic = 4;
    s.d[Screen::Bottom][BgLayer::Debug].cells[0][2] = bgEntry(1, 3);
    Frame f = draw(s.e, s.d);
    CHECK(f.at(16, 0) == green && f.at(17, 0) == green); // the label: block (16, 0) supplies (17, 0)
    CHECK(f.at(16, 1) == green);                         // ... and (16, 1)
    CHECK(f.at(18, 0) == grey);                          // the next block starts on a transparent pixel
    CHECK(f.at(1, 0) == grey);                           // the sprite's first column is in block 0..1, which starts outside it
    CHECK(f.at(2, 0) == red && f.at(8, 0) == red);
    CHECK(f.atBottom(16, 0) == green && f.atBottom(17, 0) == blue); // the debug text never pixelates

    s.d[Screen::Top].effects.mosaic = 1;
    f = draw(s.e, s.d);
    CHECK(f.at(17, 0) == blue && f.at(1, 0) == red);
}

TEST(screen_api_sets_and_resets_effects)
{
    screen::reset();
    screen::dim(Screen::Top, 10);
    const ScreenEffects &top = screen::effects(Screen::Top);
    CHECK(top.effect == ColorEffect::Darken && top.level == 10 && top.targets == screen::Layers::Game);
    CHECK(!(top.targets & screen::Layers::Labels));
    CHECK(screen::effects(Screen::Bottom) == ScreenEffects{});

    screen::brighten(Screen::Top, 4, screen::Layers::Labels); // replaces the dim: one colour effect per screen
    CHECK(top.effect == ColorEffect::Brighten && top.level == 4 && top.targets == fx_target::BG1);
    screen::dim(Screen::Top, 0); // level 0: off
    CHECK(top.effect == ColorEffect::None && top.targets == 0);

    screen::setBrightness(Screen::Bottom, -16);
    screen::setMosaic(Screen::Bottom, 16);
    CHECK(screen::effects(Screen::Bottom).brightness == -16 && screen::effects(Screen::Bottom).mosaic == 16);

    CHECK_PANICS(screen::setBrightness(Screen::Top, 17));
    CHECK_PANICS(screen::dim(Screen::Top, -1));
    CHECK_PANICS(screen::setMosaic(Screen::Top, 0));

    screen::reset();
    CHECK(screen::effects(Screen::Top) == ScreenEffects{} && screen::effects(Screen::Bottom) == ScreenEffects{});
}

TEST(renderer_passes_screen_effects_on)
{
    Node2D root;
    SceneTree tree;
    Renderer renderer;
    DisplayState display;
    tree.setRoot(root);

    screen::dim(Screen::Top, 6);
    screen::setMosaic(Screen::Bottom, 3);
    tree.propagate();
    renderer.build(root, ScreenLayout{}, display);
    CHECK(display[Screen::Top].effects == screen::effects(Screen::Top));
    CHECK(display[Screen::Bottom].effects.mosaic == 3);

    screen::reset();
    renderer.build(root, ScreenLayout{}, display);
    CHECK(display[Screen::Top].effects == ScreenEffects{});
}
