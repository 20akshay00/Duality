// The compositor (docs/compositor.html): ScreenWindows onto the hardware's windows, the line
// table, line programs (WaveEffect, PerspectiveEffect), sprites drawn as the object window,
// and the PC host drawing windows' rules.

#include "duality/nodes/2d/perspective_effect.h"
#include "duality/nodes/2d/screen_window.h"
#include "duality/nodes/2d/sprite2d.h"
#include "duality/nodes/2d/wave_effect.h"
#include "duality/nodes/tree/renderer.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/platform/pc/display_emulator.h"
#include "tests/check.h"
#include "tests/host_platform.h"

#include <cstdlib>

namespace {

void noPixels(Canvas &) {}
Texture shapeTexture = Texture::procedural("test/compositor_shape", 16, 16, noPixels);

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

TEST(sprites_drawn_as_windows_are_marked_for_the_object_window)
{
    Scene scene;
    Sprite2D shape;
    shape.setTexture(&shapeTexture);
    shape.position = {50, 50};
    shape.asWindow = true;
    shape.opacity = 8; // a window shape is never translucent
    scene.root.addChild(shape);
    scene.frame();
    CHECK(scene.top().spriteCount == 1 && scene.top().sprites[0].window && !scene.top().sprites[0].translucent);
    CHECK(!scene.top().lines); // no ScreenWindow uses it: no windows
}

TEST(wave_effect_moves_each_line_by_a_sine)
{
    Scene scene;
    WaveEffect wave;
    wave.amplitude = 8;
    wave.wavelength = 64;
    wave.labels = true;
    wave.top = 10;
    scene.root.addChild(wave);
    scene.frame();
    const LineTable &t = *scene.top().lines;
    CHECK(t.lines[5].images[0].refX == 0);                // above `top`: untouched
    CHECK(t.lines[64].images[0].refX == 0);               // sin(a whole wave) = 0
    CHECK(t.lines[16].images[0].refX == -8 * 256);        // a quarter wave: the crest
    CHECK(t.lines[48].images[1].refX == 8 * 256);         // three quarters: the trough (back layer too)
    CHECK(int16_t(t.lines[16].labelScrollX) == -8);
}

TEST(perspective_effect_places_each_line_of_the_floor)
{
    Scene scene;
    PerspectiveEffect floor;
    floor.layer = ImageLayer::Back;
    floor.horizon = 40;
    floor.height = 32;
    floor.focal = 128;
    floor.position = {200, 300};
    scene.root.addChild(floor);
    scene.frame();
    const LineTable &t = *scene.top().lines;
    const ImagePlacement &sky = t.lines[30].images[1];
    CHECK(sky.pa == 0 && sky.pc == 0 && sky.refX < 0); // above the horizon: nowhere in the map
    // 32 lines below the horizon: one screen pixel is 1 floor pixel, 128 ahead; looking up the image.
    const ImagePlacement &near = t.lines[72].images[1];
    CHECK(near.pa == 256 && near.pc == 0);
    CHECK(near.refX == (200 - 128) * 256 && near.refY == (300 - 128) * 256);
    CHECK(t.lines[72].images[0] == (ImagePlacement{256, 0, 0, 256, 0, 72 * 256})); // the front layer: as placed
}

// The PC host draws each region by its rule: a spotlight, everything dimmed but inside it.
TEST(soft_windows_show_what_their_rules_allow)
{
    DisplayEmulator e;
    const uint16_t grey = 16 | (16 << 5) | (16 << 10);
    e.setBackdrop(Engine::Main, grey);
    DisplayState d;
    static LineTable table;
    for (LineState &l : table.lines)
        l.window0 = maskSpan(100, 140);
    ScreenState &top = d[Engine::Main];
    top.lines = &table;
    top.windows.enabled[0] = true;
    top.windows.inside[0] = window_rule::ALL & ~window_rule::EFFECTS; // the light: no dim
    top.windows.outside = window_rule::ALL;
    top.effects.effect = ColorEffect::Darken;
    top.effects.targets = fx_target::BACKDROP;
    top.effects.level = 8;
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

TEST(block_allocator_limit_refuses_while_blocks_past_it_are_taken)
{
    BlockAllocator<8> a;
    CHECK(a.allocate(2) == 0);
    CHECK(a.setLimit(4) && a.allocate(3) == -1 && a.allocate(2) == 2);
    CHECK(a.setLimit(8) && a.allocate(3) == 4);
    CHECK(!a.setLimit(4) && a.limit() == 8);
}
