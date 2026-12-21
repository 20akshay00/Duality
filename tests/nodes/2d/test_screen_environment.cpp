// Tests for ScreenEnvironment: its properties become the screen's effects every frame, the
// tint reaches every palette on the screen, and leaving the tree puts the screen back.

#include "duality/nodes/2d/canvas/sprite2d.h"
#include "duality/nodes/2d/effects/screen_environment.h"
#include "duality/nodes/servers/renderer.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/render/2d/screen_effects.h"
#include "duality/render/textures/sprite_palettes.h"
#include "duality/render/textures/texture.h"
#include "tests/check.h"
#include "tests/host_platform.h"

namespace {

const uint16_t PALETTE[] = {rgb15(31, 31, 31), rgb15(20, 10, 0)};
const uint8_t TILES[8 * 8 / 2] = {};
const uint16_t TICKS[] = {1};
const TextureData SPRITE_DATA{SpriteFormat::Bpp4, 8, 8, 2, 1, PALETTE, TILES, TICKS, 0, nullptr};
Texture spriteTexture = Texture::fromData("test/environment_sprite", SPRITE_DATA);

struct Scene
{
    Node2D root;
    SceneTree tree;
    Renderer renderer;
    DisplayState display;
    ScreenLayout layout;

    Scene()
    {
        screen::reset();
        tree.setRoot(root);
    }
    ~Scene() { screen::reset(); }
    void frame()
    {
        tree.process();
        tree.propagate();
        renderer.build(root, layout, display);
    }
};

} // namespace

TEST(screen_environment_sets_its_screens_effects_every_frame)
{
    Scene scene;
    ScreenEnvironment env;
    env.screens = Screens::Bottom;
    env.brightness = -4;
    env.fade = -10;
    env.mosaic = 3;
    scene.root.addChild(env);
    scene.frame();
    const ScreenEffects &bottom = scene.display[Engine::Sub].effects;
    CHECK(bottom.brightness == -4 && bottom.effect == ColorEffect::Darken && bottom.level == 10);
    CHECK(bottom.targets == screen::Layers::Game && bottom.mosaic == 3);
    CHECK(scene.display[Engine::Main].effects.effect == ColorEffect::None); // not its screen

    env.fade = 6; // positive: towards white, labels too
    env.fadeLabels = true;
    scene.frame();
    CHECK(scene.display[Engine::Sub].effects.effect == ColorEffect::Brighten);
    CHECK(scene.display[Engine::Sub].effects.targets == (screen::Layers::Game | screen::Layers::Labels));

    env.removeFromParent(); // gone: the screen as normal again
    scene.frame();
    CHECK(scene.display[Engine::Sub].effects.effect == ColorEffect::None && scene.display[Engine::Sub].effects.mosaic == 1);
}

TEST(screen_environment_tint_reaches_every_palette_and_the_backdrop)
{
    host_platform::reset();
    Scene scene;
    Sprite2D s;
    s.setTexture(&spriteTexture);
    s.position = {20, 20};
    scene.root.addChild(s);
    ScreenEnvironment env;
    env.screens = Screens::Top;
    env.tint = Color::rgb(31, 0, 0);
    env.backdrop = Color(rgb15(10, 20, 30));
    scene.root.addChild(env);
    scene.frame();
    const int slot = spriteTexture.paletteSlot(Engine::Main);
    CHECK(scene.display[Engine::Main].sprites[0].palette == slot); // its own palette, uploaded tinted
    CHECK(host_platform::counters().spritePalette[0][slot * 16 + 1] == rgb15(31, 0, 0));
    CHECK(host_platform::counters().spritePalette[0][slot * 16 + 2] == rgb15(20, 0, 0));
    CHECK(host_platform::counters().bgPalette[0][0] == rgb15(10, 0, 0)); // the backdrop, tinted too
    CHECK(host_platform::counters().spritePalette[1][slot * 16 + 1] != rgb15(31, 0, 0) ||
          spriteTexture.paletteSlot(Engine::Sub) != slot); // the bottom screen isn't tinted

    env.removeFromParent(); // the colours come back
    scene.frame();
    CHECK(host_platform::counters().spritePalette[0][slot * 16 + 1] == rgb15(31, 31, 31));
}

TEST(only_the_main_engine_echoes)
{
    Scene scene;
    ScreenEnvironment env;
    env.screens = Screens::Bottom;
    env.echo = 8;
    scene.root.addChild(env);
    CHECK_PANICS(scene.frame());
    env.screens = Screens::Both; // both: the main engine's screen echoes
    scene.frame();
    CHECK(scene.display[Engine::Main].effects.echo == 8 && scene.display[Engine::Sub].effects.echo == 0);
    env.removeFromParent();
}
