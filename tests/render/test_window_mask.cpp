// Window masks: iris and wipe (step 8c, docs/learning/transitions.html section 5): the window
// runs per line, the tables a transition computes, and the PC host's display emulator drawing
// a mask like windows 0 and 1 with WININ / WINOUT.

#include "duality/nodes/servers/renderer.h"
#include "duality/nodes/tree/transition.h"
#include "duality/platform/pc/ds_display/display_emulator.h"
#include "tests/check.h"

#include <vector>

namespace {

const ScreenLayout LAYOUT{}; // top screen y 0..191, bottom 256..447

uint16_t win0(uint32_t line) { return uint16_t(line); }
uint16_t win1(uint32_t line) { return uint16_t(line >> 16); }
bool covered(uint32_t line, int x) { return inMaskSpan(win0(line), x) || inMaskSpan(win1(line), x); }
int coveredCount(uint32_t line)
{
    int n = 0;
    for (int x = 0; x < 256; x++)
        n += covered(line, x);
    return n;
}

WindowMask table(const Transition &t, int amount, Engine s)
{
    WindowMask c{};
    if (t.kind == Transition::Kind::Iris)
        window_mask::iris(t.centreX, t.centreY, amount, s, LAYOUT, c);
    else
        window_mask::wipe(t.from, amount, s, LAYOUT, c);
    return c;
}

} // namespace

TEST(mask_spans_use_the_window_register_format)
{
    CHECK(maskSpan(10, 20) == ((10 << 8) | 20));
    CHECK(maskSpan(128, 256) == (128 << 8)); // X2 = 256 is written as 0
    CHECK(maskSpan(5, 5) == 0);              // empty: no window on this line
    CHECK(inMaskSpan(maskSpan(128, 256), 255) && !inMaskSpan(maskSpan(128, 256), 127));
    CHECK(inMaskSpan(maskSpan(0, 1), 0) && !inMaskSpan(maskSpan(0, 1), 1));
    CHECK(!inMaskSpan(0, 0));
}

TEST(mask_iris_closes_on_its_centre_across_both_screens)
{
    const Transition t = Transition::iris(10, Vector2{128, 96}); // the top screen's centre
    // Open: nothing covered anywhere.
    for (Engine s : {Engine::Main, Engine::Sub})
        for (uint32_t line : table(t, 0, s).lines)
            CHECK(line == 0);
    // Closed: every pixel of every line, through both windows (one can't span 256).
    const WindowMask closed = table(t, 256, Engine::Sub);
    CHECK(coveredCount(closed.lines[0]) == 256 && win0(closed.lines[0]) != 0 && win1(closed.lines[0]) != 0);

    // Half way: radius rMax / 2. rMax: to the bottom screen's far corners, sqrt(128^2 + 352^2) = 374, + 1.
    const WindowMask top = table(t, 128, Engine::Main), bottom = table(t, 128, Engine::Sub);
    const int r = 375 * 128 / 256; // 187
    CHECK(coveredCount(top.lines[96]) == 0);           // the centre line: 128 +- 187 spans the screen
    CHECK(coveredCount(bottom.lines[191]) == 256);     // world y 447: 351 below the centre, outside
    const int dy = 256 - 96;                           // the bottom screen's first line
    int h = 0;
    while ((h + 1) * (h + 1) <= r * r - dy * dy)
        h++;
    CHECK(coveredCount(bottom.lines[0]) == 256 - (2 * h + 1));
    CHECK(!covered(bottom.lines[0], 128) && covered(bottom.lines[0], 128 - h - 1) && covered(bottom.lines[0], 128 + h + 1));
    CHECK(top.lines[192] == top.lines[0]); // the extra entry the HBlank after the last line reads
}

TEST(mask_wipes_sweep_from_their_side)
{
    const WindowMask left = table(Transition::wipe(8, Side::Left), 64, Engine::Main);
    CHECK(coveredCount(left.lines[0]) == 64 && covered(left.lines[0], 63) && !covered(left.lines[0], 64));
    CHECK(left.lines[100] == left.lines[0]);
    const WindowMask right = table(Transition::wipe(8, Side::Right), 64, Engine::Sub);
    CHECK(coveredCount(right.lines[5]) == 64 && covered(right.lines[5], 192) && !covered(right.lines[5], 191));
    CHECK(coveredCount(table(Transition::wipe(8, Side::Left), 256, Engine::Main).lines[0]) == 256);

    // From the top, in world space: half way is world y 224, in the gap: the top screen
    // covered, the bottom one not yet.
    const Transition down = Transition::wipe(8, Side::Top);
    CHECK(coveredCount(table(down, 128, Engine::Main).lines[191]) == 256);
    CHECK(coveredCount(table(down, 128, Engine::Sub).lines[0]) == 0);
    CHECK(coveredCount(table(down, 160, Engine::Sub).lines[0]) == 256); // edge at 280
    CHECK(coveredCount(table(down, 160, Engine::Sub).lines[30]) == 0);
    const Transition up = Transition::wipe(8, Side::Bottom);
    CHECK(coveredCount(table(up, 64, Engine::Sub).lines[191]) == 256);
    CHECK(coveredCount(table(up, 64, Engine::Main).lines[191]) == 0);
}

TEST(mask_player_sets_the_cover_and_takes_the_colour_effect)
{
    TransitionPlayer p;
    DisplayState d;
    d[Engine::Main].effects.effect = ColorEffect::Darken; // a scene dim
    d[Engine::Main].effects.level = 6;
    d[Engine::Main].effects.targets = fx_target::OBJ;
    p.apply(d, LAYOUT);
    CHECK(d[Engine::Main].effects.mask == nullptr && d[Engine::Main].effects.level == 6); // no transition

    p.start(Transition::iris(4, Fade::White));
    p.step();
    p.apply(d, LAYOUT);
    const ScreenEffects &e = d[Engine::Main].effects;
    CHECK(e.mask != nullptr && e.effect == ColorEffect::Brighten && e.targets == fx_target::BACKDROP && e.level == 16);
    CHECK(e.brightness == 0); // a mask doesn't fade
    const WindowMask *first = e.mask;
    d = DisplayState{};
    p.apply(d, LAYOUT);
    CHECK(d[Engine::Main].effects.mask != first); // the other buffer: the DS may still read the last one
    CHECK(d[Engine::Sub].effects.mask != nullptr);

    TransitionPlayer fade;
    fade.start(Transition::fade(4));
    fade.step();
    DisplayState f;
    fade.apply(f, LAYOUT);
    CHECK(f[Engine::Main].effects.mask == nullptr && f[Engine::Main].effects.brightness == -4);
}

TEST(soft_mask_shows_only_the_backdrop_inside)
{
    constexpr int W = DisplayEmulator::WIDTH, H = DisplayEmulator::HEIGHT;
    DisplayEmulator e;
    const uint16_t red = 31, grey = 8 | (8 << 5) | (8 << 10);
    e.setBackdrop(Engine::Main, grey);
    e.setExtPalette(Engine::Main, 0, 1, &red, 1);
    std::vector<uint8_t> tex(64 * 64, 1);
    DisplayState d;
    OamEntry &o = d[Engine::Main].sprites[0];
    o.width = o.height = 64;
    o.tiles = e.upload(Engine::Main, tex.data(), 64, 64, SpriteFormat::Bpp8); // red over x, y 0..63
    d[Engine::Main].spriteCount = 1;

    WindowMask mask{};
    for (uint32_t &line : mask.lines)
        line = maskSpan(0, 32) | uint32_t(maskSpan(48, 256)) << 16; // open: x 32..47
    ScreenEffects &fx = d[Engine::Main].effects;
    fx.mask = &mask;
    fx.effect = ColorEffect::Darken;
    fx.targets = fx_target::BACKDROP | fx_target::OBJ; // OBJ too: outside the mask it must not apply
    fx.level = 16;
    static Renderer composer; // the mask reaches the windows through the line table
    composer.composeLines(d);

    std::vector<uint32_t> top(W * H), bottom(W * H);
    e.render(d, top.data(), bottom.data());
    CHECK(top[10] == 0xFF000000u);                                  // covered: the backdrop, darkened to black
    CHECK(top[40] == DisplayEmulator::toArgb(red));                // the opening: the sprite, no effect
    CHECK(top[100 * W + 40] == DisplayEmulator::toArgb(grey));     // the opening, below the sprite: backdrop, no effect
    CHECK(top[100 * W + 200] == 0xFF000000u);
    CHECK(bottom[0] == DisplayEmulator::toArgb(0));                // the other screen: no mask
}
