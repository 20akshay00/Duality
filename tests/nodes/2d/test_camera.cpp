// Tests for Camera2D (following, both screens or one, limits, drag margins,
// smoothing, offset), CanvasLayer and Parallax2D, through the renderer.

#include "duality/nodes/2d/canvas/camera2d.h"
#include "duality/nodes/2d/canvas/canvas_layer.h"
#include "duality/nodes/2d/canvas/parallax2d.h"
#include "duality/nodes/servers/renderer.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/render/textures/texture.h"
#include "tests/check.h"

namespace {

void noPixels(Canvas &) {}
Texture tex16 = Texture::procedural("camera_t16", 16, 16, noPixels);

struct Scene
{
    Node2D root;
    Node2D player;
    Camera2D camera;
    SceneTree tree;
    Renderer renderer;
    DisplayState display;
    ScreenLayout layout;

    Scene(Screens screens = Screens::Both)
    {
        camera.screens = screens;
        root.addChild(player);
        player.addChild(camera); // follows the player
    }
    void start() { tree.setRoot(root); }
    void frame()
    {
        tree.propagate();
        tree.updateCameras(layout);
        renderer.build(root, layout, display);
    }
    // Where sprite i of a screen is (its centre, in screen pixels).
    int x(Engine s, int i = 0) const { return display[s].sprites[i].x + 8; }
    int y(Engine s, int i = 0) const { return display[s].sprites[i].y + 8; }
};

Sprite2D *addSprite(Node &parent, Sprite2D &s, Vector2 at, Screens screens = Screens::Both)
{
    s.setTexture(&tex16);
    s.setScreens(screens);
    s.position = at;
    parent.addChild(s);
    return &s;
}

} // namespace

TEST(camera_on_both_screens_shows_one_tall_window)
{
    // The camera at (500, 600) is the top screen's middle: the window, 256 x 448
    // (192 + 64 gap + 192), starts at (372, 504). The top screen shows y 504..696,
    // the bottom 760..952.
    Scene scene;
    scene.player.position = {500, 600};
    Sprite2D up, down;
    addSprite(scene.root, up, {500, 600});
    addSprite(scene.root, down, {400, 800});
    scene.start();
    scene.frame();
    CHECK(scene.camera.screenCenter() == (Vector2{500, 600 + 128}));
    CHECK(scene.display[Engine::Main].spriteCount == 1 && scene.display[Engine::Sub].spriteCount == 1);
    CHECK(scene.x(Engine::Main) == 128 && scene.y(Engine::Main) == 96); // the player: the top screen's middle
    CHECK(scene.x(Engine::Sub) == 400 - 372 && scene.y(Engine::Sub) == 800 - 760);
}

TEST(camera_on_one_screen_leaves_the_other_fixed)
{
    Scene scene(Screens::Top);
    scene.player.position = {500, 600};
    Sprite2D a, fixedOne;
    addSprite(scene.root, a, {510, 610});
    addSprite(scene.root, fixedOne, {100, 300}, Screens::Bottom); // the bottom screen: world 256..448
    scene.start();
    scene.frame();
    CHECK(scene.x(Engine::Main) == 128 + 10 && scene.y(Engine::Main) == 96 + 10);
    CHECK(scene.x(Engine::Sub) == 100 && scene.y(Engine::Sub) == 300 - 256);
}

TEST(camera_limits_keep_the_view_inside)
{
    Scene scene(Screens::Top);
    scene.camera.limitLeft = 0;
    scene.camera.limitTop = 0;
    scene.camera.limitRight = 1000;
    scene.camera.limitBottom = 800;
    scene.player.position = {20, 20};
    scene.start();
    scene.frame();
    CHECK(scene.camera.screenCenter() == (Vector2{128, 96})); // the corner of the level
    scene.player.position = {990, 790};
    scene.frame();
    CHECK(scene.camera.screenCenter() == (Vector2{1000 - 128, 800 - 96}));
    scene.camera.limitRight = 200; // narrower than the view: centred
    scene.frame();
    CHECK(scene.camera.screenCenter().x == 100);
}

TEST(camera_drag_margins_smoothing_and_offset)
{
    Scene scene(Screens::Top);
    scene.camera.dragHorizontalEnabled = true; // 0.2 of the half width: 25.6 px
    scene.player.position = {500, 500};
    scene.start();
    scene.frame();
    scene.player.position.x += 20; // within the margin: the camera stays
    scene.frame();
    CHECK(scene.camera.screenCenter().x == 500);
    scene.player.position.x += 20; // 40 from it: follows to 25.6 behind
    scene.frame();
    CHECK(scene.camera.screenCenter().x == 514); // 540 - 25.6 = 514.4

    scene.camera.dragHorizontalEnabled = false;
    scene.camera.positionSmoothingEnabled = true;
    scene.camera.positionSmoothingSpeed = 0.5_fx;
    scene.camera.resetSmoothing();
    scene.frame(); // jumps
    CHECK(scene.camera.screenCenter().x == 540);
    scene.player.position.x += 100;
    scene.frame(); // half way
    CHECK(scene.camera.screenCenter().x == 590);
    scene.frame();
    CHECK(scene.camera.screenCenter().x == 615);

    scene.camera.positionSmoothingEnabled = false;
    scene.camera.offset = {3, -4}; // shake
    scene.frame();
    CHECK(scene.camera.screenCenter() == (Vector2{643, 496}));
}

TEST(canvas_layer_and_parallax_scroll_by_their_factor)
{
    Scene scene(Screens::Top);
    scene.player.position = {128 + 100, 96 + 40}; // the view scrolled by (100, 40)
    CanvasLayer hud;
    Parallax2D far;
    far.scrollScale = {0.5_fx, 0};
    Sprite2D world, fixedOne, distant;
    addSprite(scene.root, world, {150, 60}, Screens::Top);
    scene.root.addChild(hud);
    addSprite(hud, fixedOne, {150, 60}, Screens::Top);
    scene.root.addChild(far);
    addSprite(far, distant, {150, 60}, Screens::Top);
    scene.start();
    scene.frame();
    // Tree order at equal z: later in front, so OAM order is distant, fixedOne, world.
    CHECK(scene.x(Engine::Main, 2) == 50 && scene.y(Engine::Main, 2) == 20);  // world: moved by (100, 40)
    CHECK(scene.x(Engine::Main, 1) == 150 && scene.y(Engine::Main, 1) == 60); // hud: not at all
    CHECK(scene.x(Engine::Main, 0) == 100 && scene.y(Engine::Main, 0) == 60); // parallax: (50, 0)
}

TEST(cameras_register_and_the_last_covering_one_wins)
{
    Scene scene(Screens::Top);
    Camera2D bottom;
    bottom.screens = Screens::Bottom;
    scene.root.addChild(bottom);
    scene.start();
    CHECK(scene.tree.cameraFor(Engine::Main) == &scene.camera);
    CHECK(scene.tree.cameraFor(Engine::Sub) == &bottom);
    bottom.enabled = false;
    CHECK(scene.tree.cameraFor(Engine::Sub) == nullptr);
    bottom.enabled = true;
    scene.root.removeChild(bottom);
    CHECK(scene.tree.cameraFor(Engine::Sub) == nullptr);
}
