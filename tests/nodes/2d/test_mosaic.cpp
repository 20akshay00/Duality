// Tests for Node2D::mosaic: inherited as the largest, one size per screen for sprites and
// one for layers, only what asked for it pixelated, and a transition's mosaic over all.

#include "duality/nodes/2d/canvas/background2d.h"
#include "duality/nodes/2d/canvas/sprite2d.h"
#include "duality/nodes/servers/renderer.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/render/textures/texture.h"
#include "tests/check.h"

namespace {

void noPixels(Canvas &) {}
Texture spriteTexture = Texture::procedural("test/mosaic_sprite", 16, 16, noPixels);

const uint16_t PALETTE[] = {rgb15(31, 31, 31)};
const uint8_t BG_TILES[64] = {};
const uint16_t TICKS[] = {1};
const uint16_t BG_MAP[] = {1};
const TextureData BG_DATA{SpriteFormat::Bpp8, 8, 8, 1, 1, PALETTE, BG_TILES, TICKS, 0, nullptr,
                          TextureKind::Background, 1, BG_MAP};
Texture bgTexture = Texture::fromData("test/mosaic_bg", BG_DATA);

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

} // namespace

TEST(mosaic_is_inherited_as_the_largest)
{
    Scene scene;
    Node2D group;
    Sprite2D a, b;
    scene.root.addChild(group);
    add(group, a, {20, 20}).mosaic = 3;
    add(group, b, {40, 20});
    group.mosaic = 5;
    scene.tree.propagate();
    CHECK(a.drawnMosaic() == 5 && b.drawnMosaic() == 5);
    group.mosaic = 1;
    scene.tree.propagate();
    CHECK(a.drawnMosaic() == 3 && b.drawnMosaic() == 1);
}

TEST(only_sprites_and_layers_that_ask_are_pixelated)
{
    Scene scene;
    Sprite2D plain, blocky, blockier;
    Background2D bg;
    bg.setTexture(&bgTexture);
    scene.root.addChild(bg);
    add(scene.root, plain, {20, 20});
    add(scene.root, blocky, {40, 20}).mosaic = 4;
    add(scene.root, blockier, {60, 20}).mosaic = 6;
    scene.frame();
    const ScreenState &top = scene.top();
    CHECK(top.spriteCount == 3);
    CHECK(top.sprites[0].mosaic && top.sprites[1].mosaic && !top.sprites[2].mosaic);
    const ScreenEffects &e = top.effects;
    CHECK(e.spriteMosaic == 6 && e.mosaicLayers == 0 && e.layerMosaic == 1); // the largest sprite's
    MosaicSizes m = mosaicSizes(e);
    CHECK(m.sprites == 6 && m.layers == 1 && !m.allSprites);

    bg.mosaic = 8; // the layer too, at its own size
    scene.frame();
    CHECK(scene.top().effects.mosaicLayers == fx_target::BG2 && scene.top().effects.layerMosaic == 8);

    // A transition's mosaic (the screen's) pixelates everything, at the larger size.
    ScreenEffects screenWide = scene.top().effects;
    screenWide.mosaic = 10;
    m = mosaicSizes(screenWide);
    CHECK(m.allSprites && m.sprites == 10 && m.layers == 10);
    CHECK(m.layerBits == (fx_target::BG1 | fx_target::BG2 | fx_target::BG3));
}
