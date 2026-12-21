// Particles3D (3D-21): layers from an effect or from code, room from the tree's pool given back on leaving,
// one-shots and `finished`, local and world space, and the renderer drawing them among the translucent
// meshes with its counts.

#include "duality/nodes/3d/camera3d.h"
#include "duality/nodes/3d/particles3d.h"
#include "duality/nodes/servers/renderer_3d.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/platform/display_state.h"
#include "duality/platform/three_d/geometry_list.h"
#include "tests/check.h"

namespace {

const ParticleLayerData TEST_LAYERS[] = {
    {.name = "puff", .burst = 10, .lifetime = fx12(1) / 2},
    {.name = "glow", .rate = 30, .lifetime = 1, .blend = ParticleBlend::Cutout},
};
ParticleEffect testEffect("test/blast", TEST_LAYERS, 2, "");

struct Rig
{
    Particle store[256];
    ParticlePool pool;
    Node root;
    Camera3D camera;
    Particles3D particles;
    SceneTree tree;
    Rig()
    {
        pool.init(store, 256);
        tree.setParticlePool(&pool);
        root.addChild(camera);
        root.addChild(particles);
    }
    void frames(int n)
    {
        for (int i = 0; i < n; i++)
        {
            tree.process();
            tree.propagate();
        }
    }
};

struct Finished : Node
{
    int count = 0;
    void onFinished(Particles3D &) { count++; }
};

} // namespace

TEST(particles3d_takes_an_effects_layers_and_gives_its_room_back)
{
    static Rig r;
    r.particles.effect = "test/blast";
    r.tree.setRoot(r.root);
    CHECK(r.particles.layer(0).data() == &TEST_LAYERS[0]);
    CHECK(r.particles.layer(1).data() == &TEST_LAYERS[1]);
    CHECK(r.pool.blocksInUse() == 2); // 10, and 31: a block each
    r.frames(1);
    CHECK(r.particles.aliveCount() == 10);
    r.root.removeChild(r.particles);
    CHECK(r.pool.blocksInUse() == 0);
    r.root.addChild(r.particles);
    r.particles.effect = nullptr;
}

TEST(particles3d_layers_from_code_with_overrides)
{
    static Rig r;
    r.tree.setRoot(r.root);
    CHECK(r.particles.setLayer(2, "test/blast/puff"));
    CHECK(!r.particles.setLayer(3, "test/blast/nothing"));
    r.particles.setLayerEmissionScale(2, 2);
    r.frames(1);
    CHECK(r.particles.aliveCount() == 20);
    CHECK(r.pool.blocksInUse() == 1); // asked for 10 when set, before the scale: thinner, as documented
    CHECK(r.particles.layer(2).capacity() == 32);
    r.particles.setLayer(2, nullptr);
    CHECK(r.pool.blocksInUse() == 0);
}

TEST(particles3d_one_shot_finishes)
{
    static Rig r;
    r.particles.setLayer(0, "test/blast/puff");
    r.particles.oneShot = true;
    static Finished f;
    r.particles.finished.connect<&Finished::onFinished>(&f);
    r.tree.setRoot(r.root);
    r.frames(1);
    CHECK(r.particles.aliveCount() == 10);
    CHECK(!r.particles.emitting);
    r.frames(29);
    CHECK(f.count == 0);
    r.frames(3); // half a second's life over
    CHECK(r.particles.aliveCount() == 0);
    CHECK(f.count == 1);
    r.frames(5);
    CHECK(f.count == 1);
    r.particles.emitting = true; // again: the burst again
    r.frames(1);
    CHECK(r.particles.aliveCount() == 10);
    r.particles.finished.disconnect<&Finished::onFinished>(&f);
}

TEST(particles3d_one_shot_runs_a_steady_rate_for_one_lifetime)
{
    static Rig r;
    r.particles.setLayer(0, "test/blast/glow"); // 30 a second, living 1 second
    r.particles.oneShot = true;
    r.tree.setRoot(r.root);
    r.frames(59);
    CHECK(r.particles.emitting);
    r.frames(1);
    CHECK(!r.particles.emitting);
    CHECK(r.particles.aliveCount() >= 29 && r.particles.aliveCount() <= 31);
}

TEST(particles3d_world_and_local_space)
{
    static Rig r;
    r.particles.setLayer(0, "test/blast/puff");
    r.particles.position = {2, 0, 0};
    r.tree.setRoot(r.root);
    r.frames(2); // the global transform is the frame before's
    r.particles.restart();
    r.frames(1);
    CHECK((r.particles.layer(0).particles()[0].position == Vector3{2, 0, 0})); // world: born where the node is

    r.particles.localCoords = true;
    r.particles.restart();
    r.frames(1);
    CHECK(r.particles.layer(0).particles()[0].position == Vector3::ZERO); // local: at the node's origin
}

TEST(particles3d_drawn_with_translucent_meshes)
{
    static Rig r;
    r.particles.effect = "test/blast";
    r.particles.position = {0, 0, -3};
    r.tree.setRoot(r.root);
    r.frames(3);
    static uint32_t words[8192];
    static GeometryCall calls[64];
    GeometryList list{words, 8192, calls, 64};
    ThreeDState registers;
    const renderer_3d::Frame3D f = renderer_3d::build(r.root, list, registers);
    CHECK(f.translucent);
    CHECK(f.particles.quads == r.particles.aliveCount());
    CHECK(f.particles.words > 0);
}
