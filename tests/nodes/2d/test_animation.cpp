// Tests for AnimatedSprite2D (step 6b) and Sprite2D.frame: frame timing, the three
// directions, looping and `finished`, speed, names; and the renderer showing the frame.

#include "duality/nodes/2d/canvas/animated_sprite2d.h"
#include "duality/nodes/servers/renderer.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/render/textures/texture.h"
#include "tests/check.h"
#include "tests/host_platform.h"

namespace {

// A 4bpp 8x8 texture with 6 frames: Run = frames 0-3 (2, 1, 1, 3 ticks), Bounce = 4-5.
const uint16_t PALETTE[] = {31};
const uint8_t TILES[6 * 32] = {};
const uint16_t TICKS[] = {2, 1, 1, 3, 1, 1};
const TextureAnimation ANIMS[] = {
    {"Run", 0, 4, AnimationDirection::Forward},
    {"Back", 0, 4, AnimationDirection::Reverse},
    {"Swing", 0, 4, AnimationDirection::PingPong},
    {"Bounce", 4, 2, AnimationDirection::Forward},
};
const TextureData DATA{SpriteFormat::Bpp4, 8, 8, 1, 6, PALETTE, TILES, TICKS, 4, ANIMS};
Texture animTexture = Texture::fromData("test/anim", DATA);

// The frames shown over `n` frames of the tree (one tree.process() each).
std::vector<int> run(SceneTree &tree, AnimatedSprite2D &s, int n)
{
    std::vector<int> shown;
    for (int i = 0; i < n; i++)
    {
        tree.process();
        shown.push_back(s.frame);
    }
    return shown;
}

struct Listener : Node // signals connect to nodes (they track the target's lifetime)
{
    int count = 0;
    void onFinished(AnimatedSprite2D &) { count++; }
};

} // namespace

TEST(anim_forward_follows_frame_ticks_and_loops)
{
    AnimatedSprite2D s;
    s.setTexture(&animTexture);
    s.setAnimation("Run");
    SceneTree tree;
    tree.setRoot(s);
    // Each frame is shown for its ticks: 0 twice, 1 once, 2 once, 3 three times, then again.
    CHECK((run(tree, s, 9) == std::vector<int>{0, 1, 2, 3, 3, 3, 0, 0, 1}));
}

TEST(anim_reverse_and_ping_pong)
{
    AnimatedSprite2D s;
    s.setTexture(&animTexture);
    s.setAnimation("Back");
    SceneTree tree;
    tree.setRoot(s);
    // 3 (3 ticks), 2, 1, 0 (2 ticks), then 3 again
    CHECK((run(tree, s, 7) == std::vector<int>{3, 3, 2, 1, 0, 0, 3}));

    AnimatedSprite2D p;
    p.setTexture(&animTexture);
    p.setAnimation("Swing");
    SceneTree tree2;
    tree2.setRoot(p);
    // 0 0 1 2 3 3 3 2 1 | 0 0 ... : there and back, the ends not repeated
    CHECK((run(tree2, p, 11) == std::vector<int>{0, 1, 2, 3, 3, 3, 2, 1, 0, 0, 1}));
}

TEST(anim_one_shot_stops_on_the_last_frame_and_emits_finished)
{
    AnimatedSprite2D s;
    s.setTexture(&animTexture);
    s.setAnimation("Bounce");
    s.loop = false;
    Listener l;
    s.finished.connect<&Listener::onFinished>(&l);
    SceneTree tree;
    tree.setRoot(s);
    CHECK((run(tree, s, 4) == std::vector<int>{5, 5, 5, 5}));
    CHECK(l.count == 1);
    CHECK(!s.playing);

    s.play(); // a finished one-shot starts over
    CHECK((run(tree, s, 2) == std::vector<int>{5, 5}));
    CHECK(l.count == 2);
}

TEST(anim_speed_and_changing_animation)
{
    AnimatedSprite2D s;
    s.setTexture(&animTexture);
    s.setAnimation("Run");
    s.speed = 0.5_fx; // half speed: every tick counts half
    SceneTree tree;
    tree.setRoot(s);
    CHECK((run(tree, s, 6) == std::vector<int>{0, 0, 0, 1, 1, 2}));

    s.play("Bounce"); // a different name: from its first frame
    s.speed = 1;
    CHECK((run(tree, s, 2) == std::vector<int>{5, 4}));
    s.stop();
    CHECK((run(tree, s, 3) == std::vector<int>{4, 4, 4}));
}

TEST(anim_default_and_unknown_names)
{
    AnimatedSprite2D s; // no name: the texture's first animation ("Run")
    s.setTexture(&animTexture);
    SceneTree tree;
    tree.setRoot(s);
    CHECK((run(tree, s, 3) == std::vector<int>{0, 1, 2}));

    AnimatedSprite2D bad;
    bad.setTexture(&animTexture);
    bad.setAnimation("Fly");
    SceneTree tree2;
    tree2.setRoot(bad);
    CHECK_PANICS(tree2.process());
}

TEST(anim_registered_for_scene_files)
{
    const TypeInfo *t = registry::find("AnimatedSprite2D");
    CHECK(t && t->inherits(Sprite2D::TYPE));
    CHECK(t && t->findProperty("animation") && t->findProperty("animation")->type == PropType::String);
    CHECK(t && t->findProperty("frame")); // inherited from Sprite2D
    CHECK(t && t->findSignal(core::hashName("finished")));
}

TEST(render_shows_the_sprites_frame)
{
    host_platform::reset();
    AnimatedSprite2D s;
    s.setTexture(&animTexture);
    s.position = {100, 50};
    SceneTree tree;
    tree.setRoot(s);
    Renderer renderer;
    DisplayState d;
    const ScreenLayout layout;

    s.frame = 3;
    tree.propagate();
    renderer.build(s, layout, d);
    const int base = animTexture.tiles(Engine::Main, 0).value;
    CHECK(d[Engine::Main].spriteCount == 1);
    CHECK(d[Engine::Main].sprites[0].tiles.value == base + 3); // 8x8 4bpp: one block per frame
    CHECK(d[Engine::Main].sprites[0].format == SpriteFormat::Bpp4);

    s.frame = 99; // out of range: frame 0
    renderer.build(s, layout, d);
    CHECK(d[Engine::Main].sprites[0].tiles.value == base);
}
