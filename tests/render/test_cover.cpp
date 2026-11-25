// Covers: iris and wipe (step 8c, docs/transitions.html section 5): the window
// runs per line, the tables a transition computes, and the PC soft engine drawing
// a cover like windows 0 and 1 with WININ / WINOUT.

#include "duality/platform/pc/soft_sprite_engine.h"
#include "duality/nodes/tree/transition.h"
#include "tests/check.h"

#include <vector>

namespace {

const ScreenLayout LAYOUT{}; // top screen y 0..191, bottom 256..447

uint16_t win0(uint32_t line) { return uint16_t(line); }
uint16_t win1(uint32_t line) { return uint16_t(line >> 16); }
bool covered(uint32_t line, int x) { return inCoverRun(win0(line), x) || inCoverRun(win1(line), x); }
int coveredCount(uint32_t line)
{
    int n = 0;
    for (int x = 0; x < 256; x++)
        n += covered(line, x);
    return n;
}

CoverTable table(const Transition &t, int amount, Screen s)
{
    CoverTable c{};
    if (t.kind == Transition::Kind::Iris)
        cover::iris(t.centreX, t.centreY, amount, s, LAYOUT, c);
    else
        cover::wipe(t.from, amount, s, LAYOUT, c);
    return c;
}

} // namespace

TEST(cover_runs_use_the_window_register_format)
{
    CHECK(coverRun(10, 20) == ((10 << 8) | 20));
    CHECK(coverRun(128, 256) == (128 << 8)); // X2 = 256 is written as 0
    CHECK(coverRun(5, 5) == 0);              // empty: no window on this line
    CHECK(inCoverRun(coverRun(128, 256), 255) && !inCoverRun(coverRun(128, 256), 127));
    CHECK(inCoverRun(coverRun(0, 1), 0) && !inCoverRun(coverRun(0, 1), 1));
    CHECK(!inCoverRun(0, 0));
}

TEST(cover_iris_closes_on_its_centre_across_both_screens)
{
    const Transition t = Transition::iris(10, Vector2{128, 96}); // the top screen's centre
    // Open: nothing covered anywhere.
    for (Screen s : {Screen::Top, Screen::Bottom})
        for (uint32_t line : table(t, 0, s).lines)
            CHECK(line == 0);
    // Closed: every pixel of every line, through both windows (one can't span 256).
    const CoverTable closed = table(t, 256, Screen::Bottom);
    CHECK(coveredCount(closed.lines[0]) == 256 && win0(closed.lines[0]) != 0 && win1(closed.lines[0]) != 0);

    // Half way: radius rMax / 2. rMax: to the bottom screen's far corners, sqrt(128^2 + 352^2) = 374, + 1.
    const CoverTable top = table(t, 128, Screen::Top), bottom = table(t, 128, Screen::Bottom);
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

TEST(cover_wipes_sweep_from_their_side)
{
    const CoverTable left = table(Transition::wipe(8, Side::Left), 64, Screen::Top);
    CHECK(coveredCount(left.lines[0]) == 64 && covered(left.lines[0], 63) && !covered(left.lines[0], 64));
    CHECK(left.lines[100] == left.lines[0]);
    const CoverTable right = table(Transition::wipe(8, Side::Right), 64, Screen::Bottom);
    CHECK(coveredCount(right.lines[5]) == 64 && covered(right.lines[5], 192) && !covered(right.lines[5], 191));
    CHECK(coveredCount(table(Transition::wipe(8, Side::Left), 256, Screen::Top).lines[0]) == 256);

    // From the top, in world space: half way is world y 224, in the gap: the top screen
    // covered, the bottom one not yet.
    const Transition down = Transition::wipe(8, Side::Top);
    CHECK(coveredCount(table(down, 128, Screen::Top).lines[191]) == 256);
    CHECK(coveredCount(table(down, 128, Screen::Bottom).lines[0]) == 0);
    CHECK(coveredCount(table(down, 160, Screen::Bottom).lines[0]) == 256); // edge at 280
    CHECK(coveredCount(table(down, 160, Screen::Bottom).lines[30]) == 0);
    const Transition up = Transition::wipe(8, Side::Bottom);
    CHECK(coveredCount(table(up, 64, Screen::Bottom).lines[191]) == 256);
    CHECK(coveredCount(table(up, 64, Screen::Top).lines[191]) == 0);
}

TEST(cover_player_sets_the_cover_and_takes_the_colour_effect)
{
    TransitionPlayer p;
    DisplayState d;
    d[Screen::Top].effects.effect = ColorEffect::Darken; // a scene dim
    d[Screen::Top].effects.level = 6;
    d[Screen::Top].effects.targets = fx_target::OBJ;
    p.apply(d, LAYOUT);
    CHECK(d[Screen::Top].effects.cover == nullptr && d[Screen::Top].effects.level == 6); // no transition

    p.start(Transition::iris(4, Fade::White));
    p.step();
    p.apply(d, LAYOUT);
    const ScreenEffects &e = d[Screen::Top].effects;
    CHECK(e.cover != nullptr && e.effect == ColorEffect::Brighten && e.targets == fx_target::BACKDROP && e.level == 16);
    CHECK(e.brightness == 0); // a cover doesn't fade
    const CoverTable *first = e.cover;
    d = DisplayState{};
    p.apply(d, LAYOUT);
    CHECK(d[Screen::Top].effects.cover != first); // the other buffer: the DS may still read the last one
    CHECK(d[Screen::Bottom].effects.cover != nullptr);

    TransitionPlayer fade;
    fade.start(Transition::fade(4));
    fade.step();
    DisplayState f;
    fade.apply(f, LAYOUT);
    CHECK(f[Screen::Top].effects.cover == nullptr && f[Screen::Top].effects.brightness == -4);
}

TEST(soft_cover_shows_only_the_backdrop_inside)
{
    constexpr int W = SoftSpriteEngine::WIDTH, H = SoftSpriteEngine::HEIGHT;
    SoftSpriteEngine e;
    const uint16_t red = 31, grey = 8 | (8 << 5) | (8 << 10);
    e.setBackdrop(Screen::Top, grey);
    e.setExtPalette(Screen::Top, 0, 1, &red, 1);
    std::vector<uint8_t> tex(64 * 64, 1);
    DisplayState d;
    OamEntry &o = d[Screen::Top].sprites[0];
    o.width = o.height = 64;
    o.tiles = e.upload(Screen::Top, tex.data(), 64, 64, SpriteFormat::Bpp8); // red over x, y 0..63
    d[Screen::Top].spriteCount = 1;

    CoverTable cover{};
    for (uint32_t &line : cover.lines)
        line = coverRun(0, 32) | uint32_t(coverRun(48, 256)) << 16; // open: x 32..47
    ScreenEffects &fx = d[Screen::Top].effects;
    fx.cover = &cover;
    fx.effect = ColorEffect::Darken;
    fx.targets = fx_target::BACKDROP | fx_target::OBJ; // OBJ too: outside the cover it must not apply
    fx.level = 16;

    std::vector<uint32_t> top(W * H), bottom(W * H);
    e.render(d, top.data(), bottom.data());
    CHECK(top[10] == 0xFF000000u);                                  // covered: the backdrop, darkened to black
    CHECK(top[40] == SoftSpriteEngine::toArgb(red));                // the opening: the sprite, no effect
    CHECK(top[100 * W + 40] == SoftSpriteEngine::toArgb(grey));     // the opening, below the sprite: backdrop, no effect
    CHECK(top[100 * W + 200] == 0xFF000000u);
    CHECK(bottom[0] == SoftSpriteEngine::toArgb(0));                // the other screen: no cover
}
