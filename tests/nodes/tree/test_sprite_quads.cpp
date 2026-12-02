// Tests for 2D drawn through 3D (docs/3d.html, section 5g): sprite tiles as 3D texels, quads placed
// in screen space, the renderer's choice between a hardware sprite and a quad (drawAs, Auto's
// reasons, the 3D layer's priority), and a quad drawn by the PC's models of the 3D engines.

#include "duality/nodes/2d/sprite2d.h"
#include "duality/nodes/tree/renderer.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/platform/geometry_list.h"
#include "duality/platform/pc/geometry_engine.h"
#include "duality/platform/pc/rendering_engine.h"
#include "duality/platform/vram_recipe.h"
#include "duality/render/screen_plan_change.h"
#include "duality/render/sprite_quads.h"
#include "duality/render/texture.h"
#include "duality/tools/scene_converter.h" // parseColor, colorText
#include "tests/check.h"
#include "tests/host_platform.h"

#include <vector>

namespace {

constexpr int QUARTER_TURN = 8192; // binary radians

void fillOne(Canvas &c)
{
    for (int y = 0; y < c.height; y++)
        for (int x = 0; x < c.width; x++)
            c.set(x, y, 1);
}
Texture quadTexture = Texture::procedural("test/quad_sprite", 8, 8, fillOne); // 8bpp, entry 1 everywhere

ScreenPlan threeDPlan()
{
    ScreenPlan p;
    p.roles[0] = LayerRole::ThreeD;
    p.roles[2] = p.roles[3] = LayerRole::Off;
    return p;
}

// A tree on the 3D recipe whose main engine shows 3D; the renderer gets a command list.
struct QuadScene
{
    Node2D root;
    SceneTree tree;
    Renderer renderer;
    DisplayState display;
    ScreenLayout layout;
    std::vector<uint32_t> words = std::vector<uint32_t>(8192);
    GeometryList list{words.data(), 8192};

    QuadScene(bool threeD = true)
    {
        if (threeD)
            screen_plan::change(VramRecipe::threeD(), threeDPlan(), ScreenPlan::standard());
        renderer.setGeometry(&list);
    }
    ~QuadScene() { screen_plan::change(VramRecipe::twoD(), ScreenPlan::standard(), ScreenPlan::standard()); }
    void start() { tree.setRoot(root); }
    void frame()
    {
        tree.propagate();
        list.clear();
        renderer.build(root, layout, display);
    }
    const RenderStats &stats() const { return renderer.stats(); }
};

void add(Node &parent, Sprite2D &sprite, Vector2 position)
{
    sprite.setTexture(&quadTexture);
    sprite.position = position;
    parent.addChild(sprite);
}

} // namespace

// --- Texels from tiles ---------------------------------------------------------------------------

TEST(sprite_tiles_untile_into_rows)
{
    // 16x8 at 8bpp: two tiles side by side; texel (x, y) = tile x/8's byte y*8 + x%8.
    uint8_t tiles[128], rows[128];
    for (int i = 0; i < 128; i++)
        tiles[i] = uint8_t(i);
    textures_3d::untile(tiles, 16, 8, false, rows);
    CHECK(rows[0] == 0 && rows[7] == 7 && rows[8] == 64 && rows[15] == 71);
    CHECK(rows[16] == 8 && rows[16 + 8] == 72); // row 1
    // 4bpp: 4 bytes a tile row; the bytes (two texels each, left in the low half) move whole.
    uint8_t rows4[64];
    textures_3d::untile(tiles, 16, 8, true, rows4);
    CHECK(rows4[0] == 0 && rows4[3] == 3 && rows4[4] == 32 && rows4[7] == 35);
    CHECK(rows4[8] == 4 && rows4[12] == 36); // row 1
}

TEST(a_sprite_textures_quad_form_holds_its_texels_and_palette)
{
    host_platform::reset();
    const uint16_t red = rgb15(31, 0, 0);
    render::setPalette(1, &red, 1);
    {
        QuadScene scene;
        Sprite2D sprite;
        add(scene.root, sprite, {100, 50});
        scene.start();
        CHECK(quadTexture.quadReady());
        // Entry 1 in every texel; the palette's entry 1 is the colour, entry 0 transparent.
        const uint32_t image = quadTexture.quadImage(0);
        const int32_t texels = int32_t(image & 0xFFFF) * 8;
        CHECK(host_platform::counters().textureBytes[texels] == 1 && host_platform::counters().textureBytes[texels + 63] == 1);
        CHECK((image >> 26 & 7) == uint32_t(TexelFormat::Palette256) && (image >> 29 & 1) == 1);
        const int32_t palette = int32_t(quadTexture.quadPalette()) * 16;
        CHECK(host_platform::counters().texturePalette[palette + 2] == red);
    }
    CHECK(!quadTexture.quadReady()); // its last user gone (and back to the 2D recipe)
}

TEST(a_texture_has_no_quad_form_without_3d_texture_memory)
{
    QuadScene scene(false); // the 2D recipe
    Sprite2D sprite;
    add(scene.root, sprite, {100, 50});
    scene.start();
    CHECK(!quadTexture.quadReady());
    sprite.modulate = Color(rgb15(31, 0, 0));
    scene.frame();
    CHECK(scene.stats().quads == 0 && scene.display[Engine::Main].spriteCount == 1);
}

// --- Placing a quad ------------------------------------------------------------------------------

TEST(quad_corners_in_32nds_of_a_pixel)
{
    SpriteQuad q;
    Transform2D t;
    t.origin = {100, 50};
    CHECK(SpriteQuads::place(t, 16, 8, 0, 0, q));
    CHECK(q.x[0] == 92 * 32 && q.y[0] == 46 * 32 && q.x[2] == 108 * 32 && q.y[2] == 54 * 32);
    // A quarter turn: the top-left corner goes to the top-right.
    const Transform2D turned = Transform2D::fromTRS({100, 50}, QUARTER_TURN, {1, 1});
    CHECK(SpriteQuads::place(turned, 16, 8, 0, 0, q));
    CHECK(q.x[0] == 104 * 32 && q.y[0] == 42 * 32);
    // Off the screen, or beyond what a vertex holds.
    t.origin = {-100, 50};
    CHECK(!SpriteQuads::place(t, 16, 8, 0, 0, q));
    t.origin = {3000, 50};
    CHECK(!SpriteQuads::place(t, 16, 8, 0, 0, q));
}

// --- The renderer's choice -----------------------------------------------------------------------

TEST(auto_draws_plain_sprites_as_sprites_and_tinted_or_translucent_ones_as_quads)
{
    QuadScene scene;
    Sprite2D plain, tinted, faint;
    add(scene.root, plain, {40, 40});
    add(scene.root, tinted, {80, 40});
    add(scene.root, faint, {120, 40});
    tinted.modulate = Color(rgb15(31, 16, 0));
    faint.modulate = Color(0x7FFF, 128);
    plain.zIndex = 3;  // in front of both quads: stays a hardware sprite
    tinted.zIndex = 2; // the front quad (the faint one behind it would be a quad anyway: Order)
    faint.visible = false;
    scene.start();
    scene.frame();
    CHECK(scene.display[Engine::Main].spriteCount == 1);
    CHECK(scene.stats().quads == 1 && scene.stats().quadReasons[int(QuadReason::Tint)] == 1);
    CHECK(scene.renderer.quads()[0].colour == rgb15(31, 16, 0) && scene.renderer.quads()[0].alpha == 31);
    CHECK(scene.display.threeD.priority == 1); // in front of both image layers, like a sprite
    tinted.visible = false;
    faint.visible = true;
    scene.frame();
    CHECK(scene.stats().quads == 1 && scene.stats().quadReasons[int(QuadReason::Alpha)] == 1);
    CHECK(scene.renderer.quads()[0].alpha == 16 && scene.renderer.quads()[0].colour == 0x7FFF);
    tinted.visible = true;
    faint.visible = false;
    // drawAs overrides.
    tinted.drawAs = DrawAs::Sprite;
    plain.drawAs = DrawAs::Quad;
    scene.frame();
    CHECK(scene.stats().quadReasons[int(QuadReason::Asked)] == 1 && scene.stats().quadReasons[int(QuadReason::Tint)] == 0);
    CHECK(scene.display[Engine::Main].spriteCount == 1); // the tinted one, with a palette copy
}

TEST(a_sprite_behind_a_quad_becomes_one_too)
{
    // All quads are on one layer at one priority: a hardware sprite behind a quad would show in front.
    QuadScene scene;
    Sprite2D front, back;
    add(scene.root, front, {40, 40});
    add(scene.root, back, {44, 44});
    front.modulate = Color(rgb15(0, 31, 0));
    front.zIndex = 1;
    scene.start();
    scene.frame();
    CHECK(scene.stats().quads == 2 && scene.stats().quadReasons[int(QuadReason::Order)] == 1);
    CHECK(scene.display[Engine::Main].spriteCount == 0);
    // A sprite told to stay one is drawn in front all the same, and counted.
    back.drawAs = DrawAs::Sprite;
    scene.frame();
    CHECK(scene.stats().quads == 1 && scene.stats().quadsOutOfOrder == 1);
}

TEST(no_quads_without_3d_on_the_main_engine_or_on_the_sub_engine)
{
    QuadScene scene;
    Sprite2D bottom;
    add(scene.root, bottom, {40, 256 + 40});
    bottom.setScreens(Screens::Bottom);
    bottom.modulate = Color(rgb15(31, 0, 0));
    scene.start();
    scene.frame();
    CHECK(scene.stats().quads == 0 && scene.display[Engine::Sub].spriteCount == 1);
    CHECK(scene.display.threeD.priority == THREE_D_PRIORITY);
}

TEST(quads_written_back_to_front_with_their_own_ids_when_translucent)
{
    QuadScene scene;
    Sprite2D a, b;
    add(scene.root, a, {40, 40});
    add(scene.root, b, {44, 44});
    a.modulate = b.modulate = Color(0x7FFF, 128);
    scene.start();
    scene.frame();
    scene.renderer.emitQuads(scene.list);
    GxSwap swap;
    swap.manualSort = true;
    scene.list.finish(swap);
    CHECK(scene.list.polygons() == 2);
    static GeometryEngine engine;
    engine.run(scene.list.words(), scene.list.wordCount());
    const PolygonList &kept = engine.polygons();
    CHECK(kept.polygonCount == 2);
    CHECK((kept.polygons[0].attributes >> 24) != (kept.polygons[1].attributes >> 24));
    CHECK((kept.polygons[0].attributes >> 16 & 31) == 16);
}

TEST(a_tinted_sprite_drawn_as_a_quad_shows_its_texels_times_the_tint)
{
    host_platform::reset();
    const uint16_t white = rgb15(31, 31, 31);
    render::setPalette(1, &white, 1);
    QuadScene scene;
    Sprite2D sprite;
    add(scene.root, sprite, {100, 50});
    sprite.modulate = Color(rgb15(31, 0, 0));
    scene.start();
    scene.frame();
    CHECK(scene.stats().quads == 1);
    scene.renderer.emitQuads(scene.list);
    scene.list.finish(GxSwap{});
    static GeometryEngine geometry;
    geometry.run(scene.list.words(), scene.list.wordCount());
    // The texture memory as written (the test platform keeps the bytes).
    static std::vector<uint8_t> texels(512 * 1024);
    static std::vector<uint16_t> palettes(96 * 1024 / 2);
    for (const auto &[offset, value] : host_platform::counters().textureBytes)
        texels[size_t(offset)] = value;
    for (const auto &[offset, value] : host_platform::counters().texturePalette)
        palettes[size_t(offset / 2)] = value;
    static RenderingEngine rendering;
    rendering.render(geometry.polygons(), ThreeDState{}, texels.data(), palettes.data());
    // The image covers 96..103 x 46..53, whole pixels.
    const ThreeDPixel &inside = rendering.pixel(100, 50);
    CHECK(inside.alpha == 31 && inside.r > 56 && inside.g == 0 && inside.b == 0);
    CHECK(rendering.pixel(96, 46).alpha == 31 && rendering.pixel(103, 53).alpha == 31);
    CHECK(rendering.pixel(95, 50).alpha == 0 && rendering.pixel(104, 50).alpha == 0);
    CHECK(rendering.pixel(100, 45).alpha == 0 && rendering.pixel(100, 54).alpha == 0);
}

// --- Overbright ----------------------------------------------------------------------------------

TEST(overbright_colours_combine_and_read_from_text)
{
    Color c;
    CHECK(parseColor("#ffffff+808080", c));
    CHECK(c.value == 0x7FFF && c.boost == rgb15(16, 16, 16) && c.brightens() && c.tints());
    CHECK(colorText(c) == "#ffffff+848484"); // 16 of 31, spread over 8 bits
    CHECK(parseColor("#ff000080+ff0000", c) && c.alpha == 0x80 && c.boost == rgb15(31, 0, 0));
    CHECK(!parseColor("#ffffff+80", c));
    // 1.5 times 1.5 is 2.25: kept at 2.
    const Color oneAndHalf(0x7FFF, 255, rgb15(16, 16, 16));
    CHECK((oneAndHalf * oneAndHalf) == Color(0x7FFF, 255, 0x7FFF));
}

TEST(overbright_quads_take_toon_entries_by_their_red)
{
    QuadScene scene;
    Sprite2D a, b, c;
    add(scene.root, a, {40, 40});
    add(scene.root, b, {80, 40});
    add(scene.root, c, {120, 40});
    a.modulate = Color(0x7FFF, 255, rgb15(31, 31, 31));                // a white flash
    b.modulate = Color(0x7FFF, 255, rgb15(31, 0, 0));                  // a red glow: the same red, nudged
    c.modulate = Color(0x7FFF, 255, rgb15(31, 31, 31));                // shares a's entry
    scene.start();
    scene.frame();
    CHECK(scene.stats().quads == 3 && scene.stats().overbrightLeftOut == 0);
    CHECK((scene.display.threeD.control & gx_control::HIGHLIGHT) != 0);
    int entries = 0;
    for (uint16_t t : scene.display.threeD.toonTable)
        entries += t != 0;
    CHECK(entries == 2);
    for (int i = 0; i < 3; i++)
        CHECK(scene.renderer.quads()[i].highlight);
    a.modulate = b.modulate = c.modulate = Color::white();
    scene.frame();
    CHECK((scene.display.threeD.control & gx_control::HIGHLIGHT) == 0);
}

TEST(an_overbright_quad_adds_its_brightening)
{
    host_platform::reset();
    const uint16_t grey = rgb15(16, 16, 16);
    render::setPalette(1, &grey, 1);
    QuadScene scene;
    Sprite2D sprite;
    add(scene.root, sprite, {100, 50});
    sprite.modulate = Color(0x7FFF, 255, rgb15(8, 0, 0)); // + a quarter, red only
    scene.start();
    scene.frame();
    scene.renderer.emitQuads(scene.list);
    scene.list.finish(GxSwap{});
    static GeometryEngine geometry;
    geometry.run(scene.list.words(), scene.list.wordCount());
    static std::vector<uint8_t> texels(512 * 1024);
    static std::vector<uint16_t> palettes(96 * 1024 / 2);
    for (const auto &[offset, value] : host_platform::counters().textureBytes)
        texels[size_t(offset)] = value;
    for (const auto &[offset, value] : host_platform::counters().texturePalette)
        palettes[size_t(offset / 2)] = value;
    static RenderingEngine rendering;
    rendering.render(geometry.polygons(), scene.display.threeD, texels.data(), palettes.data());
    // The grey texel (33 of 63) times the vertex red (63): 33; red gets 17 (8 of 31) more.
    const ThreeDPixel &p = rendering.pixel(100, 50);
    CHECK(p.g == 33 && p.b == 33 && p.r == 33 + 17);
}
