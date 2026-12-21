// Tests for Node2D::modulate: inheritance, tinted palette copies (render/2d/palette_tints.h)
// for sprites, layers and labels, and the alpha as translucency.

#include "duality/asset_pipeline/scenes/scene_converter.h"
#include "duality/nodes/2d/canvas/background2d.h"
#include "duality/nodes/2d/canvas/sprite2d.h"
#include "duality/nodes/servers/renderer.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/nodes/tree/tween.h"
#include "duality/render/textures/sprite_palettes.h"
#include "duality/render/textures/texture.h"
#include "tests/check.h"
#include "tests/host_platform.h"

namespace {

const uint16_t PALETTE[] = {rgb15(31, 31, 31), rgb15(20, 10, 0)};
const uint8_t TILES[2 * 8 * 8 / 2] = {}; // 4bpp 8x8, one frame
const uint16_t TICKS[] = {1};
const TextureData SPRITE_DATA{SpriteFormat::Bpp4, 8, 8, 2, 1, PALETTE, TILES, TICKS, 0, nullptr};
Texture spriteTexture = Texture::fromData("test/modulate_sprite", SPRITE_DATA);

const uint8_t BG_TILES[64] = {};
const uint16_t BG_MAP[] = {1};
const TextureData BG_DATA{SpriteFormat::Bpp8, 8, 8, 2, 1, PALETTE, BG_TILES, TICKS, 0, nullptr,
                          TextureKind::Background, 1, BG_MAP};
Texture bgTexture = Texture::fromData("test/modulate_bg", BG_DATA);

constexpr Color RED = Color::rgb(31, 0, 0);
constexpr Color HALF = Color(0x7FFF, 128);

struct Scene
{
    Node2D root;
    SceneTree tree;
    Renderer renderer;
    DisplayState display;
    ScreenLayout layout;

    Scene() { tree.setRoot(root); }
    void frame()
    {
        tree.propagate();
        renderer.build(root, layout, display);
    }
    const ScreenState &top() const { return display[Engine::Main]; }
};

Sprite2D &add(Node &parent, Sprite2D &s, Vector2 at)
{
    s.setTexture(&spriteTexture);
    s.position = at;
    parent.addChild(s);
    return s;
}

const uint16_t *slotColours(int slot) { return host_platform::counters().spritePalette[0] + slot * 16; }

} // namespace

TEST(modulate_is_inherited_and_self_modulate_is_not)
{
    Scene scene;
    Node2D parent;
    Sprite2D child;
    scene.root.addChild(parent);
    add(parent, child, {20, 20});
    parent.modulate = Color(rgb15(31, 16, 31), 128);
    parent.selfModulate = Color(0, 0); // the parent's own drawing only
    child.selfModulate = Color(rgb15(16, 31, 31));
    scene.tree.propagate();
    CHECK(parent.drawnModulate() == Color(0, 0));
    // The child: the parent's modulate times its own (white) times its selfModulate.
    CHECK(child.drawnModulate() == Color(rgb15(16, 16, 31), 128));
}

TEST(a_tinted_sprite_gets_a_tinted_copy_of_its_palette)
{
    host_platform::reset();
    Scene scene;
    Sprite2D plain, red1, red2;
    add(scene.root, plain, {20, 20});
    add(scene.root, red1, {40, 20}).modulate = RED;
    add(scene.root, red2, {60, 20}).modulate = RED;
    scene.frame();
    const int original = spriteTexture.paletteSlot(Engine::Main);
    const OamEntry *e = scene.top().sprites; // front to back: later in the tree first
    CHECK(scene.top().spriteCount == 3);
    CHECK(e[2].palette == original);                       // plain
    CHECK(e[0].palette == e[1].palette && e[0].palette != original); // the red ones share a copy
    const uint16_t *copy = slotColours(e[0].palette);
    CHECK(copy[1] == rgb15(31, 0, 0) && copy[2] == rgb15(20, 0, 0)); // tinted: only red stays
    CHECK(slotColours(original)[1] == rgb15(31, 31, 31));             // the original untouched
    CHECK(sprite_palettes::used(Engine::Main, SpriteFormat::Bpp4) == 2);

    // Untinted again: the copy is freed at the end of the frame.
    red1.modulate = red2.modulate = Color::white();
    scene.frame();
    CHECK(scene.top().sprites[0].palette == original);
    CHECK(sprite_palettes::used(Engine::Main, SpriteFormat::Bpp4) == 1);
}

TEST(a_changing_tint_keeps_its_palette_slot)
{
    host_platform::reset();
    Scene scene;
    Sprite2D s;
    add(scene.root, s, {20, 20}).modulate = RED;
    scene.frame();
    const int slot = scene.top().sprites[0].palette;
    s.modulate = Color::rgb(0, 31, 0); // a tween: a new tint every frame
    scene.frame();
    CHECK(scene.top().sprites[0].palette == slot);
    CHECK(slotColours(slot)[1] == rgb15(0, 31, 0)); // tinted again, in place
    CHECK(sprite_palettes::used(Engine::Main, SpriteFormat::Bpp4) == 2);
}

TEST(tints_past_the_free_slots_are_drawn_untinted_and_counted)
{
    host_platform::reset();
    Scene scene;
    static Sprite2D sprites[17];
    for (int i = 0; i < 17; i++)
        add(scene.root, sprites[i], {Vector2{8 + i * 8, 20}}).modulate = Color(uint16_t(i)); // 17 different tints
    scene.frame();
    // 16 slots: one is the texture's own, 15 copies; 2 drawn untinted.
    CHECK(sprite_palettes::used(Engine::Main, SpriteFormat::Bpp4) == 16);
    CHECK(scene.renderer.stats().tintsLeftOut[0] == 2);
    for (Sprite2D &s : sprites)
        s.removeFromParent();
}

TEST(a_tinted_background_draws_its_cells_with_a_tinted_palette)
{
    host_platform::reset();
    Scene scene;
    Background2D bg;
    bg.setTexture(&bgTexture);
    scene.root.addChild(bg);
    scene.frame();
    const int original = bgTexture.paletteSlot(Engine::Main);
    const ImageMap &map = *scene.top().images[0].map;
    CHECK((map.cells[0][0] >> 12) == original);
    const uint32_t version = scene.top().images[0].version;

    bg.modulate = RED;
    scene.frame();
    const int tinted = map.cells[0][0] >> 12;
    CHECK(tinted != original && scene.top().images[0].version != version);
    CHECK(host_platform::counters().bgExtPalette[0][tinted][1] == rgb15(31, 0, 0));
    CHECK(host_platform::counters().bgExtPalette[0][tinted][2] == rgb15(20, 0, 0));

    // Its alpha: the layer is translucent.
    bg.modulate = HALF;
    scene.frame();
    CHECK((map.cells[0][0] >> 12) == original); // white: the image's own palette again
    CHECK(scene.top().effects.alpha == 8 && scene.top().effects.alphaTargets != 0);
}

TEST(modulate_alpha_is_the_sprites_translucency)
{
    Scene scene;
    Node2D group;
    Sprite2D a;
    scene.root.addChild(group);
    add(group, a, {20, 20});
    group.modulate = HALF; // fades the whole group
    scene.frame();
    CHECK(scene.top().spriteCount == 1 && scene.top().sprites[0].translucent && scene.top().effects.alpha == 8);
    group.modulate = Color(0x7FFF, 0);
    scene.frame();
    CHECK(scene.top().spriteCount == 0); // invisible: not drawn
}

TEST(colours_with_alpha_tween_and_convert)
{
    Node2D n;
    SceneTree tree;
    tree.setRoot(n);
    n.createTween().tweenProperty(n, "modulate", Color(0, 0), 2).setTrans(Trans::Linear);
    tweens::update();
    CHECK(n.modulate.alpha > 0 && n.modulate.alpha < 255 && n.modulate.red() > 0 && n.modulate.red() < 31);
    tweens::update();
    CHECK(n.modulate == Color(0, 0));
    tree.unload();

    ConvertResult r = convertScene(R"({ "nodes": [ { "name": "Root", "type": "Node2D",
        "props": { "modulate": "#ff000080" } } ] })");
    CHECK(r.ok());
    SceneData data{"m", r.bytes.data(), uint32_t(r.bytes.size())};
    tree.loadScene(data);
    CHECK(tree.root()->as<Node2D>()->modulate == Color(31, 128));
    tree.unload();
}

// --- Bitmap sprites: see-through sprites at their own alpha --------------------------------

TEST(sprites_at_another_alpha_than_the_screens_are_drawn_as_bitmaps)
{
    host_platform::reset();
    Scene scene;
    Sprite2D front, other, same;
    add(scene.root, same, {20, 20}).modulate = HALF;                     // level 8, like the front one
    add(scene.root, other, {40, 20}).modulate = Color(rgb15(31, 0, 0), 191); // level 12, tinted red
    add(scene.root, front, {60, 20}).modulate = HALF;                    // the frontmost: sets the level
    scene.frame();
    const OamEntry *e = scene.top().sprites;
    CHECK(scene.top().spriteCount == 3 && scene.top().effects.alpha == 8);
    CHECK(e[0].format == SpriteFormat::Bpp4 && e[0].translucent);
    CHECK(e[1].format == SpriteFormat::Bitmap && !e[1].translucent && e[1].alpha == 11); // (11 + 1) / 16
    CHECK(e[2].format == SpriteFormat::Bpp4 && e[2].translucent);
    CHECK(scene.renderer.stats().bitmapSprites[0] == 1 && scene.renderer.stats().alphaMismatches[0] == 0);
    // Its pixels: rgb15 with bit 15 set, tinted (no palette to tint); index 0 transparent.
    const std::vector<uint8_t> &px = host_platform::counters().lastSpriteWrite;
    CHECK(px.size() == 8 * 8 * 2 && px[0] == 0 && px[1] == 0); // the texture's pixels are all index 0

    // Opaque again: its run is freed at the end of the frame.
    const int live = host_platform::counters().liveTiles[0];
    other.modulate = Color::white();
    scene.frame();
    CHECK(scene.top().sprites[1].format == SpriteFormat::Bpp4 && host_platform::counters().liveTiles[0] == live - 1);
}

TEST(without_vram_for_a_bitmap_a_sprite_takes_the_screens_alpha)
{
    host_platform::reset();
    host_platform::counters().spriteBlocksFree = 0;
    Scene scene;
    Sprite2D front, other;
    add(scene.root, other, {40, 20}).modulate = Color(0x7FFF, 191);
    add(scene.root, front, {60, 20}).modulate = HALF;
    scene.frame();
    CHECK(scene.top().sprites[1].format == SpriteFormat::Bpp4 && scene.top().sprites[1].translucent);
    CHECK(scene.renderer.stats().alphaMismatches[0] == 1);
    host_platform::counters().spriteBlocksFree = -1;
}

TEST(the_screen_tint_is_kept_per_engine)
{
    sprite_palettes::setScreenTint(Engine::Main, RED);
    CHECK(sprite_palettes::screenTint(Engine::Main) == RED);
    CHECK(sprite_palettes::screenTint(Engine::Sub) == Color::white());
    sprite_palettes::setScreenTint(Engine::Main, Color::white()); // the next test's scene starts untinted
    CHECK(sprite_palettes::screenTint(Engine::Main) == Color::white());
}
