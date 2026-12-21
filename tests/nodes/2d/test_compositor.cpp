// The compositor (docs/learning/compositor.html): ScreenWindows onto the hardware's windows, the line
// table, line effects (layer, screen and raw: WaveEffect, PerspectiveEffect, GradientEffect),
// sprites drawn as the object window, and the PC host drawing each line's registers.

#include "duality/nodes/2d/canvas/background2d.h"
#include "duality/nodes/2d/canvas/sprite2d.h"
#include "duality/nodes/2d/effects/gradient_effect.h"
#include "duality/nodes/2d/effects/perspective_effect.h"
#include "duality/nodes/2d/effects/raw_line_effect.h"
#include "duality/nodes/2d/effects/screen_environment.h"
#include "duality/nodes/2d/effects/screen_window.h"
#include "duality/nodes/2d/effects/wave_effect.h"
#include "duality/nodes/3d/camera3d.h"
#include "duality/render/textures/screen_plan_change.h"
#include "duality/nodes/servers/renderer.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/platform/pc/ds_display/display_emulator.h"
#include "duality/render/2d/screen_effects.h"
#include "tests/check.h"
#include "tests/host_platform.h"

#include <cstdlib>

namespace {

void noPixels(Canvas &) {}
Texture shapeTexture = Texture::procedural("test/compositor_shape", 16, 16, noPixels);

const uint16_t BG_PALETTE[] = {rgb15(31, 31, 31)};
const uint8_t BG_TILES[64] = {};
const uint16_t BG_TICKS[] = {1};
const uint16_t BG_MAP[] = {1};
const TextureData BG_DATA{SpriteFormat::Bpp8, 8, 8, 1, 1, BG_PALETTE, BG_TILES, BG_TICKS, 0, nullptr,
                          TextureKind::Background, 1, BG_MAP};
Texture bgTexture = Texture::fromData("test/compositor_bg", BG_DATA);

// A Background2D on a layer, at the origin, on the top screen.
void addLayer(Node &parent, Background2D &bg, ImageLayer layer)
{
    bg.setTexture(&bgTexture);
    bg.layer = layer == ImageLayer::Front ? "Front" : "Back"; // the standard plan's names
    bg.setScreens(Screens::Top);
    parent.addChild(bg);
}

// A tree rendered with the default layout (bottom screen at world y 256).
struct Scene
{
    Node2D root;
    SceneTree tree;
    Renderer renderer;
    DisplayState display;
    ScreenLayout layout;

    Scene()
    {
        host_platform::reset();
        tree.setRoot(root);
    }
    void frame()
    {
        tree.propagate();
        renderer.build(root, layout, display);
    }
    const ScreenState &top() const { return display[Engine::Main]; }
    const ScreenState &bottom() const { return display[Engine::Sub]; }
};

int spanLeft(uint16_t span) { return span >> 8; }
int spanRight(uint16_t span) { return (span & 0xFF) ? (span & 0xFF) : 256; }

} // namespace

TEST(screen_windows_take_the_hardware_windows_in_tree_order)
{
    Scene scene;
    ScreenWindow a, b, c, sprites;
    a.position = {100, 50};
    a.size = {40, 20};
    a.insideEffects = true;
    a.outsideSprites = false;
    b.shape = WindowShape::Ellipse;
    b.position = {128, 120};
    b.size = {60, 40};
    c.position = {10, 10}; // a third shaped window: none left
    sprites.shape = WindowShape::Sprites;
    for (Node *n : {static_cast<Node *>(&a), static_cast<Node *>(&b), static_cast<Node *>(&c),
                    static_cast<Node *>(&sprites)})
        scene.root.addChild(*n);
    scene.frame();

    const ScreenState &top = scene.top();
    CHECK(top.lines != nullptr);
    CHECK(top.windows.enabled[0] && top.windows.enabled[1] && top.windows.enabled[2]);
    CHECK(top.windows.inside[0] == window_rule::ALL);               // a: everything, effects too
    CHECK(top.windows.outside == (window_rule::ALL & ~window_rule::OBJ)); // the first window's outside
    CHECK(scene.renderer.stats().windowsLeftOut[0] == 1);           // c
    // a: lines 40..59, x 80..119.
    CHECK(top.lines->lines[39].window0 == 0 && top.lines->lines[60].window0 == 0);
    CHECK(spanLeft(top.lines->lines[40].window0) == 80 && spanRight(top.lines->lines[40].window0) == 120);
    // b: an ellipse 60 x 40 centred on (128, 120): widest in the middle, symmetric, narrow at the ends.
    const uint16_t middle = top.lines->lines[120].window1, edge = top.lines->lines[101].window1;
    CHECK(spanLeft(middle) == 98 && spanRight(middle) == 158);
    CHECK(spanRight(edge) - spanLeft(edge) < 30 && std::abs(spanLeft(edge) + spanRight(edge) - 256) <= 1);
    CHECK(top.lines->lines[99].window1 == 0);
    // The bottom screen: the windows are on Both, but there's nothing in its part of the world.
    CHECK(scene.display[Engine::Sub].windows.enabled[0]);
}

TEST(an_ellipse_past_the_right_edge_leaves_no_stray_line)
{
    // The DS's window edges are a latch (set at x == X1, cleared at x == X2, kept between lines):
    // played over the frame twice, no line may be lit left of its own span.
    Scene scene;
    ScreenWindow light;
    light.shape = WindowShape::Ellipse;
    light.position = {248, 96};
    light.size = {120, 88};
    scene.root.addChild(light);
    scene.frame();
    const LineTable &table = *scene.top().lines;
    bool inside = false;
    int stray = 0, toTheEdge = 0;
    for (int pass = 0; pass < 2; pass++)
        for (int y = 0; y < 192; y++)
        {
            const uint16_t span = table.lines[y].window0;
            const int x1 = span >> 8, x2 = span & 0xFF;
            toTheEdge += span != 0 && x2 == 0;
            for (int x = 0; x < 256; x++)
            {
                if (x == x2)
                    inside = false;
                else if (x == x1)
                    inside = true;
                if (pass == 1 && inside && (span == 0 || x < x1))
                    stray++;
            }
        }
    CHECK(toTheEdge > 0); // most of its lines still reach the edge
    CHECK(stray == 0);
}

TEST(sprites_drawn_as_windows_are_marked_for_the_object_window)
{
    Scene scene;
    Sprite2D shape;
    shape.setTexture(&shapeTexture);
    shape.position = {50, 50};
    shape.asWindow = true;
    shape.modulate = Color(0x7FFF, 128); // a window shape is never translucent
    scene.root.addChild(shape);
    scene.frame();
    CHECK(scene.top().spriteCount == 1 && scene.top().sprites[0].window && !scene.top().sprites[0].translucent);
    CHECK(!scene.top().lines); // no ScreenWindow uses it: no windows
}

TEST(wave_effect_moves_each_line_by_a_sine)
{
    Scene scene;
    Background2D back, front;
    addLayer(scene.root, back, ImageLayer::Back);
    addLayer(scene.root, front, ImageLayer::Front);
    WaveEffect wave; // under the back layer: only it waves
    wave.amplitude = 8;
    wave.wavelength = 64;
    wave.top = 10;
    back.addChild(wave);
    scene.frame();
    const LineTable &t = *scene.top().lines;
    const int b = int(ImageLayer::Back), f = int(ImageLayer::Front);
    const int32_t x0 = t.lines[5].images[b].refX;        // as placed (the image at the origin)
    CHECK(t.lines[64].images[b].refX == x0);              // sin(a whole wave) = 0
    CHECK(t.lines[16].images[b].refX == x0 - 8 * 256);    // a quarter wave: the crest
    CHECK(t.lines[48].images[b].refX == x0 + 8 * 256);    // three quarters: the trough
    CHECK(t.lines[16].images[f].refX == t.lines[5].images[f].refX); // the front layer: untouched
    CHECK(t.words == LINE_SHORT_WORDS);                   // only placement varies: 13 words a line
    CHECK(!scene.bottom().lines);                         // its layer isn't on the bottom screen
}

TEST(a_layer_effect_under_the_current_camera_moves_the_3d_picture)
{
    Scene scene;
    const VramRecipe oldRecipe = screen_plan::recipe();
    const ScreenPlan oldMain = screen_plan::current(Engine::Main), oldSub = screen_plan::current(Engine::Sub);
    ScreenPlan plan;
    plan.roles[0] = LayerRole::ThreeD;
    plan.roles[2] = plan.roles[3] = LayerRole::Off;
    screen_plan::change(VramRecipe::threeD(), plan, ScreenPlan::standard());
    Camera3D camera, other;
    scene.root.addChild(camera);
    scene.root.addChild(other);
    camera.setCurrent(true);
    WaveEffect wave, ignored;
    wave.amplitude = 8;
    wave.wavelength = 64;
    ignored.amplitude = 20;
    camera.addChild(wave);
    other.addChild(ignored); // not the current camera: its effect doesn't apply
    scene.frame();
    const LineTable &t = *scene.top().lines;
    CHECK(t.lines[0].threeDScrollX == 0);
    CHECK(t.lines[16].threeDScrollX == uint16_t(-8 & 0x1FF)); // a quarter wave: the crest, as for an image layer
    CHECK(t.lines[48].threeDScrollX == 8);
    CHECK(t.lines[16].labelScrollX == 0); // the text layer: untouched
    screen_plan::change(oldRecipe, oldMain, oldSub); // as the other tests expect
}

TEST(perspective_effect_places_each_line_of_the_floor)
{
    Scene scene;
    Background2D ground;
    addLayer(scene.root, ground, ImageLayer::Back);
    PerspectiveEffect floor;
    floor.horizon = 40;
    floor.height = 32;
    floor.focal = 128;
    floor.position = {200, 300};
    ground.addChild(floor);
    scene.frame();
    const LineTable &t = *scene.top().lines;
    const ImagePlacement &sky = t.lines[30].images[1];
    CHECK(sky.pa == 0 && sky.pc == 0 && sky.refX < 0); // above the horizon: nowhere in the map
    // 32 lines below the horizon: one screen pixel is 1 floor pixel, 128 ahead; looking up the image.
    const ImagePlacement &near = t.lines[72].images[1];
    CHECK(near.pa == 256 && near.pc == 0);
    CHECK(near.refX == (200 - 128) * 256 && near.refY == (300 - 128) * 256);
    CHECK(t.lines[72].images[0] == (ImagePlacement{256, 0, 0, 256, 0, 72 * 256})); // the front layer: as placed
    CHECK(scene.top().images[1].map->cols == 1); // the image loaded whole (it places the layer itself)
}

TEST(a_repeating_picture_fills_the_map_and_wraps)
{
    // A WaveEffect shifts lines sideways: without repeat, what comes in at the edges is nothing
    // (the map doesn't wrap); with the picture's repeat, more of the picture.
    Scene scene;
    Background2D water;
    addLayer(scene.root, water, ImageLayer::Back);
    WaveEffect wave;
    water.addChild(wave);
    scene.frame();
    const int b = int(ImageLayer::Back);
    CHECK(scene.top().images[b].wrap && scene.top().images[b].map->cols == IMAGE_COLS); // what the screen sees, in a ring
    water.repeat = true;
    scene.frame();
    CHECK(scene.top().images[b].wrap && scene.top().images[b].map->cols == 64); // the map filled, wrapping
    // Placed anywhere, even far off the screen, it still covers it: the placement modulo the map.
    water.position = {-5000, 0};
    scene.frame();
    CHECK(scene.top().images[b].wrap && scene.top().images[b].placement.refX == (5000 % 512) * 256);
    water.position = {0, 0};
    // A PerspectiveEffect over a repeating picture: the floor goes on past drawDistance.
    PerspectiveEffect floor;
    floor.horizon = 40;
    floor.drawDistance = 16;
    water.removeChild(wave);
    water.addChild(floor);
    scene.frame();
    CHECK(scene.top().lines->lines[41].images[b].pa != 0); // just below the horizon: far, still shown
    water.repeat = false;
    scene.frame();
    CHECK(scene.top().lines->lines[41].images[b].pa == 0); // past drawDistance: nothing
}

// The PC host draws each region by its rule: a spotlight, everything dimmed but inside it.
TEST(soft_windows_show_what_their_rules_allow)
{
    DisplayEmulator e;
    const uint16_t grey = 16 | (16 << 5) | (16 << 10);
    e.setBackdrop(Engine::Main, grey);
    DisplayState d;
    static LineTable table;
    ScreenState &top = d[Engine::Main];
    top.windows.enabled[0] = true;
    top.windows.inside[0] = window_rule::ALL & ~window_rule::EFFECTS; // the light: no dim
    top.windows.outside = window_rule::ALL;
    top.effects.effect = ColorEffect::Darken;
    top.effects.targets = fx_target::BACKDROP;
    top.effects.level = 8;
    for (int y = 0; y <= 192; y++) // the table carries every register: the frame's, and the window's edges
    {
        table.lines[y] = lineRegisters(top, y);
        table.lines[y].window0 = maskSpan(100, 140);
    }
    top.lines = &table;
    std::vector<uint32_t> out(DisplayEmulator::WIDTH * DisplayEmulator::HEIGHT), bottom(out.size());
    e.render(d, out.data(), bottom.data());
    CHECK(out[50 * 256 + 120] == DisplayEmulator::toArgb(grey));                          // inside: as it is
    CHECK(out[50 * 256 + 20] == DisplayEmulator::toArgb(8 | (8 << 5) | (8 << 10)));      // outside: dimmed by half
}

// The echo (display capture): each frame is blended with the last one shown, so a picture
// that changes fades into the new one; the main engine's sprites get half their VRAM.
TEST(soft_echo_blends_each_frame_with_the_last)
{
    DisplayEmulator e;
    const uint16_t white = 31 | (31 << 5) | (31 << 10);
    e.setBackdrop(Engine::Main, white);
    DisplayState d;
    d[Engine::Main].effects.echo = 8; // half of the old stays
    e.updateEcho(8);
    std::vector<uint32_t> top(DisplayEmulator::WIDTH * DisplayEmulator::HEIGHT), bottom(top.size());
    e.render(d, top.data(), bottom.data()); // white over the cleared (black) capture: half
    CHECK(top[0] == DisplayEmulator::toArgb(15 | (15 << 5) | (15 << 10)));
    e.render(d, top.data(), bottom.data()); // 31 / 2 + 15 / 2 = 23
    CHECK(top[0] == DisplayEmulator::toArgb(23 | (23 << 5) | (23 << 10)));
    CHECK(bottom[0] == DisplayEmulator::toArgb(0)); // the sub engine doesn't echo

    // The loan: sprites past 64 KB can't be uploaded while it is on, and are again after.
    std::vector<uint8_t> big(64 * 64, 1);
    for (int i = 0; i < 15; i++) // 15 x 4 KB = 60 KB
        e.upload(Engine::Main, big.data(), 64, 64, SpriteFormat::Bpp8);
    CHECK_PANICS(e.upload(Engine::Main, big.data(), 64, 64, SpriteFormat::Bpp8, 2));
    e.updateEcho(0);
    e.upload(Engine::Main, big.data(), 64, 64, SpriteFormat::Bpp8, 2);
    CHECK_PANICS(e.updateEcho(8)); // now they don't fit in half
}

// A recipe change ends a running echo (the title's echo, then a 3D scene: the scene change has
// already reset the effects, but the echo ends only at the next present).
TEST(soft_a_recipe_change_ends_the_echo)
{
    DisplayEmulator e;
    e.updateEcho(8);
    e.setRecipe(VramRecipe::threeD()); // no bank to lend: must not still be lending one
    e.setRecipe(VramRecipe::twoD());
    e.updateEcho(8); // and it can start again
    e.updateEcho(0);
}

TEST(block_allocator_limit_refuses_while_blocks_past_it_are_taken)
{
    BlockAllocator<8> a;
    CHECK(a.allocate(2) == 0);
    CHECK(a.setLimit(4) && a.allocate(3) == -1 && a.allocate(2) == 2);
    CHECK(a.setLimit(8) && a.allocate(3) == 4);
    CHECK(!a.setLimit(4) && a.limit() == 8);
}

// A bitmap sprite blends at its own alpha, whatever the screen's level.
TEST(soft_bitmap_sprites_blend_at_their_own_alpha)
{
    DisplayEmulator e;
    e.setBackdrop(Engine::Main, 0); // black under it
    const TileHandle run = e.reserve(Engine::Main, spriteBlocks(8, 8, SpriteFormat::Bitmap));
    uint8_t pixels[8 * 8 * 2];
    for (int i = 0; i < 64; i++)
    {
        pixels[i * 2] = uint8_t(31 | (31 << 5)); // white, opaque (bit 15)
        pixels[i * 2 + 1] = uint8_t(((31 << 10 | 31 << 5) >> 8) | 0x80);
    }
    e.write(Engine::Main, run, pixels, sizeof pixels);
    DisplayState d;
    ScreenState &top = d[Engine::Main];
    top.spriteCount = 1;
    OamEntry &s = top.sprites[0];
    s.x = 10;
    s.y = 10;
    s.width = s.height = 8;
    s.format = SpriteFormat::Bitmap;
    s.tiles = run;
    s.alpha = 7; // (7 + 1) / 16: half
    top.effects.alpha = 16;
    std::vector<uint32_t> out(DisplayEmulator::WIDTH * DisplayEmulator::HEIGHT), bottom(out.size());
    e.render(d, out.data(), bottom.data());
    CHECK(out[12 * 256 + 12] == DisplayEmulator::toArgb(15 | (15 << 5) | (15 << 10)));
    CHECK(out[12 * 256 + 30] == DisplayEmulator::toArgb(0));
}

// --- Line effects on colour: fog, gradients, fades, raw registers ---------------------------

TEST(fog_makes_the_floor_see_through_line_by_line)
{
    Scene scene;
    Background2D ground;
    addLayer(scene.root, ground, ImageLayer::Back);
    PerspectiveEffect floor;
    floor.horizon = 40;
    floor.height = 32;
    floor.focal = 128;
    floor.drawDistance = 512;
    floor.fog = 16;
    ground.addChild(floor);
    scene.frame();
    const LineTable &t = *scene.top().lines;
    const uint8_t back = fx_target::BG2 << int(ImageLayer::Back);
    // Far (just below the horizon): blended into the backdrop; near the bottom: hardly.
    CHECK((t.lines[50].blendControl & back) && (t.lines[50].blendControl >> BLEND_MODE_SHIFT & 3) == 1);
    CHECK((t.lines[50].blendAlpha & 31) == 4);                     // 409 of 512 away: 16 - 16 * 409 / 512
    CHECK((t.lines[190].blendControl & back) == 0);               // 27 away: opaque
    CHECK((t.lines[30].blendControl & back) == 0); // above the horizon: no floor, no fog
    CHECK(t.words == LINE_WORDS);                  // the blending varies: 18 words a line
}

TEST(gradient_effect_gives_the_backdrop_a_colour_per_line)
{
    Scene scene;
    ScreenEnvironment look;
    look.screens = Screens::Top;
    GradientEffect sky;
    sky.from = Color::rgb(0, 0, 0);
    sky.to = Color::rgb(30, 0, 0);
    sky.top = 0;
    sky.bottom = 192;
    scene.root.addChild(look);
    look.addChild(sky);
    scene.frame();
    const LineTable &t = *scene.top().lines;
    CHECK(t.hasBackdrop);
    CHECK(t.backdrop[0] == 0 && t.backdrop[96] == rgb15(15, 0, 0) && t.backdrop[191] == rgb15(30, 0, 0));
    CHECK(!scene.bottom().lines);
    screen::reset();
}

TEST(only_one_screen_gets_a_backdrop_per_line)
{
    Scene scene;
    ScreenEnvironment look; // both screens
    GradientEffect sky;
    scene.root.addChild(look);
    look.addChild(sky);
    scene.frame();
    CHECK(scene.top().lines->hasBackdrop && !scene.bottom().lines->hasBackdrop);
    CHECK(scene.renderer.stats().gradientsLeftOut[1] == 1);
    screen::reset();
}

TEST(a_layer_effect_must_be_under_a_layer)
{
    Scene scene;
    WaveEffect lost;
    CHECK_PANICS(scene.root.addChild(lost));
}

namespace {
// Every other band of 8 lines: outside the windows nothing shows (a raw register: WINOUT).
struct Bands : RawLineEffect
{
    void line(Engine, int y, LineState &r) const override
    {
        if ((y / 8) & 1)
            r.windowOut = 0;
    }
};
} // namespace

TEST(raw_line_effects_write_the_registers)
{
    Scene scene;
    ScreenWindow spot; // a window, so outside means something
    spot.shape = WindowShape::Rect;
    spot.size = {16, 16};
    spot.position = {8, 8};
    scene.root.addChild(spot);
    Bands bands;
    bands.screens = Screens::Top;
    scene.root.addChild(bands);
    scene.frame();
    const LineTable &t = *scene.top().lines;
    CHECK((t.lines[4].windowOut & 0x3F) == window_rule::ALL && t.lines[12].windowOut == 0 && t.words == LINE_WORDS);
}

// The PC host reads each line's blending registers: a fade only on the lines the table says.
TEST(soft_blending_registers_apply_line_by_line)
{
    DisplayEmulator e;
    e.setBackdrop(Engine::Main, rgb15(31, 31, 31));
    DisplayState d;
    static LineTable t;
    for (int y = 0; y <= 192; y++)
    {
        t.lines[y] = lineRegisters(d[Engine::Main], y);
        t.lines[y].blendControl = y < 96 ? uint16_t(3 << BLEND_MODE_SHIFT | fx_target::BACKDROP) : 0;
        t.lines[y].blendFade = 16;
    }
    d[Engine::Main].lines = &t;
    std::vector<uint32_t> out(DisplayEmulator::WIDTH * DisplayEmulator::HEIGHT), bottom(out.size());
    e.render(d, out.data(), bottom.data());
    CHECK(out[10 * 256 + 100] == DisplayEmulator::toArgb(0));                    // faded to black
    CHECK(out[150 * 256 + 100] == DisplayEmulator::toArgb(rgb15(31, 31, 31))); // not faded
}

TEST(soft_backdrop_gradient_shows_line_by_line)
{
    DisplayEmulator e;
    DisplayState d;
    static LineTable t;
    for (int y = 0; y <= 192; y++)
    {
        t.lines[y] = lineRegisters(d[Engine::Main], y);
        t.backdrop[y] = uint16_t(y < 96 ? rgb15(31, 0, 0) : rgb15(0, 0, 31));
    }
    t.hasBackdrop = true;
    d[Engine::Main].lines = &t;
    std::vector<uint32_t> out(DisplayEmulator::WIDTH * DisplayEmulator::HEIGHT), bottom(out.size());
    e.render(d, out.data(), bottom.data());
    CHECK(out[10 * 256] == DisplayEmulator::toArgb(rgb15(31, 0, 0)));
    CHECK(out[150 * 256] == DisplayEmulator::toArgb(rgb15(0, 0, 31)));
}
