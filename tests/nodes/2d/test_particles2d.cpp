// Tests for Particles2D (F5): emission cycles, lifetimes, motion, frames over a particle's life, one-shots
// and `finished`, and the renderer drawing one unrotated sprite per particle.

#include "duality/nodes/2d/particles/particles2d.h"
#include "duality/nodes/servers/renderer.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/render/textures/texture.h"
#include "tests/check.h"
#include "tests/host_platform.h"

namespace {

// A 4bpp 8x8 texture with 4 frames.
const uint16_t PALETTE[] = {31};
const uint8_t TILES[4 * 32] = {};
const uint16_t TICKS[] = {1, 1, 1, 1};
const TextureData DATA{SpriteFormat::Bpp4, 8, 8, 1, 4, PALETTE, TILES, TICKS, 0, nullptr};
Texture puffTexture = Texture::fromData("test/puff", DATA);

ParticleSettings2D still(int amount, fx12 lifetime)
{
    ParticleSettings2D s;
    s.amount = amount;
    s.lifetime = lifetime;
    s.speed = 0;
    return s;
}

struct Listener : Node
{
    int count = 0;
    void onFinished(Particles2D &) { count++; }
};

} // namespace

TEST(particles2d_steady_emission_fills_amount_and_no_more)
{
    // 10 a second-long cycle: one every 6 frames, each living 60 frames.
    ParticleEmitter2D e;
    const ParticleSettings2D s = still(10, 1);
    int most = 0;
    for (int f = 0; f < 180; f++)
    {
        e.step(s, {}, true);
        most = std::max(most, e.alive());
    }
    CHECK(most == 10);
    CHECK(e.alive() == 10);
}

TEST(particles2d_explosive_bursts_once_a_cycle_and_dies_after_its_lifetime)
{
    ParticleEmitter2D e;
    ParticleSettings2D s = still(8, fx12(1) / 2); // 30 frames
    s.explosive = true;
    CHECK(!e.step(s, {}, true));
    CHECK(e.alive() == 8);
    for (int f = 1; f < 30; f++)
        e.step(s, {}, false);
    CHECK(e.alive() == 8); // shown on 30 frames: the birth frame and 29 more
    e.step(s, {}, false);
    CHECK(e.alive() == 0);
}

TEST(particles2d_cycle_ends_after_one_lifetime)
{
    ParticleEmitter2D e;
    const ParticleSettings2D s = still(4, fx12(1) / 6); // 10 frames
    int endedAt = -1;
    for (int f = 0; f < 10 && endedAt < 0; f++)
        if (e.step(s, {}, true))
            endedAt = f;
    CHECK(endedAt == 9);
}

TEST(particles2d_move_by_speed_direction_and_gravity)
{
    ParticleEmitter2D e;
    ParticleSettings2D s = still(1, 2);
    s.explosive = true;
    s.speed = 60;      // a pixel a frame
    s.direction = 0;   // to the right
    s.gravity = {0, 3600}; // a pixel per frame per frame, downwards
    e.step(s, Transform2D::fromTRS({100, 50}, 0, {1, 1}), true);
    CHECK(e.particles()[0].position.x.roundToInt() == 100); // born where the node is, not moved yet
    for (int f = 0; f < 3; f++)
        e.step(s, {}, false);
    const Particle2D &p = e.particles()[0];
    CHECK(p.position.x.roundToInt() == 103);
    CHECK(p.position.y.roundToInt() == 50 + 1 + 2 + 3);
}

TEST(particles2d_frames_play_once_over_the_lifetime)
{
    ParticleEmitter2D e;
    ParticleSettings2D s = still(1, fx12(2) / 3); // 40 frames
    s.explosive = true;
    s.frameCount = 4;
    e.step(s, {}, true);
    std::vector<int> shown;
    for (int f = 0; f < 39; f++)
    {
        if (f % 10 == 0)
            shown.push_back(ParticleEmitter2D::frameOf(e.particles()[0], s.frameCount, s.frameRate));
        e.step(s, {}, false);
    }
    CHECK((shown == std::vector<int>{0, 1, 2, 3}));
    CHECK(ParticleEmitter2D::frameOf(e.particles()[0], s.frameCount, s.frameRate) == 3);
}

TEST(particles2d_frame_rate_loops_through_the_frames)
{
    ParticleEmitter2D e;
    ParticleSettings2D s = still(1, 2);
    s.explosive = true;
    s.frameCount = 4;
    s.frameRate = 30; // a frame every 2 game frames
    e.step(s, {}, true);
    std::vector<int> shown;
    for (int f = 0; f < 10; f++)
    {
        e.step(s, {}, false);
        shown.push_back(ParticleEmitter2D::frameOf(e.particles()[0], s.frameCount, s.frameRate));
    }
    CHECK((shown == std::vector<int>{0, 1, 1, 2, 2, 3, 3, 0, 0, 1}));
}

TEST(particles2d_one_shot_stops_emitting_and_signals_finished_once)
{
    Particles2D p;
    p.setTexture(&puffTexture);
    p.oneShot = true;
    p.explosive = true;
    p.amount = 5;
    p.lifetime = fx12(1) / 6; // 10 frames
    Listener listener;
    p.finished.connect<&Listener::onFinished>(&listener);
    SceneTree tree;
    tree.setRoot(p);
    tree.process();
    CHECK(p.aliveCount() == 5);
    for (int f = 0; f < 30; f++)
        tree.process();
    CHECK(!p.emitting);
    CHECK(p.aliveCount() == 0);
    CHECK(listener.count == 1);

    p.emitting = true; // fires again
    tree.process();
    CHECK(p.aliveCount() == 5);
}

TEST(particles2d_draws_one_unrotated_sprite_per_particle)
{
    Node2D root;
    SceneTree tree;
    tree.setRoot(root);
    Particles2D p;
    p.setTexture(&puffTexture);
    p.explosive = true;
    p.amount = 3;
    p.speed = 0;
    p.position = {100, 50};
    p.rotation = 4096; // turned 45 degrees: its particles still aren't
    root.addChild(p);
    tree.propagate();
    tree.process();
    tree.propagate();
    Renderer renderer;
    DisplayState display;
    ScreenLayout layout;
    renderer.build(root, layout, display);
    const ScreenState &top = display[Engine::Main];
    CHECK(top.spriteCount == 3);
    CHECK(top.matrixCount == 0);
    for (int i = 0; i < top.spriteCount; i++)
    {
        CHECK(top.sprites[i].x == 96);
        CHECK(top.sprites[i].y == 46);
        CHECK(top.sprites[i].matrix == -1);
    }
}

TEST(particles2d_in_local_coords_move_with_the_node)
{
    Node2D root;
    SceneTree tree;
    tree.setRoot(root);
    Particles2D p;
    p.setTexture(&puffTexture);
    p.explosive = true;
    p.amount = 1;
    p.speed = 0;
    p.lifetime = 2;
    p.localCoords = true;
    p.position = {40, 40};
    root.addChild(p);
    tree.propagate();
    tree.process();
    p.position = {80, 60};
    tree.propagate();
    Renderer renderer;
    DisplayState display;
    ScreenLayout layout;
    renderer.build(root, layout, display);
    CHECK(display[Engine::Main].spriteCount == 1);
    CHECK(display[Engine::Main].sprites[0].x == 76);
    CHECK(display[Engine::Main].sprites[0].y == 56);
}
