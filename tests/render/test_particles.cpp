// Particles' simulation (3D-21): curves over age, births (bursts, rates, shapes), motion, deaths, the
// oldest giving way when a layer is full, and the pool's runs.

#include "duality/render/3d/particles/particle_emitter.h"
#include "duality/render/3d/particles/particle_pool.h"
#include "tests/check.h"

#include <cstdlib>

namespace {

bool within(int a, int b, int tolerance) { return std::abs(a - b) <= tolerance; }

Particle storage[256];

ParticleLayerData burstOf(int count)
{
    ParticleLayerData d;
    d.burst = uint16_t(count);
    d.lifetime = 1;
    return d;
}

} // namespace

// --- Curves ----------------------------------------------------------------------------------

TEST(particle_curve_interpolates_between_keys)
{
    constexpr ParticleCurve c = ParticleCurve::fromKeys({{0, 0}, {32768, 4096}, {65535, 0}});
    static_assert(c.valueAt(0) == 0);
    static_assert(c.valueAt(16384) == 2048);
    static_assert(c.valueAt(32768) == 4096);
    CHECK(within(c.valueAt(49152), 2048, 1));
    CHECK(c.valueAt(65535) == 0);
    CHECK(ParticleCurve::constant(31).valueAt(40000) == 31);
}

TEST(particle_curve_jumps_at_equal_ages)
{
    const ParticleCurve c = ParticleCurve::fromKeys({{0, 10}, {30000, 10}, {30000, 20}});
    CHECK(c.valueAt(29999) == 10);
    CHECK(c.valueAt(30000) == 20);
    CHECK(c.valueAt(60000) == 20);
}

TEST(particle_colour_curve_interpolates_each_channel)
{
    const ParticleCurve c = ParticleCurve::fromKeys({{0, 31}, {65535, 31 << 10}}); // red to blue
    const uint16_t mid = c.colourAt(32768);
    CHECK(within(mid & 31, 15, 1));
    CHECK(((mid >> 5) & 31) == 0);
    CHECK(within(mid >> 10, 15, 1));
}

// --- Births, motion, deaths --------------------------------------------------------------------

TEST(particle_burst_is_born_once)
{
    const ParticleLayerData d = burstOf(10);
    ParticleEmitter e;
    e.start(&d, storage, 64, 1);
    e.step({}, true);
    CHECK(e.alive() == 10);
    e.step({}, true);
    CHECK(e.alive() == 10);
    e.restart();
    e.step({}, true);
    CHECK(e.alive() == 20);
}

TEST(particle_rate_keeps_its_fraction)
{
    ParticleLayerData d;
    d.rate = 7; // 7 a second: 0.1167 a frame
    d.lifetime = 2;
    ParticleEmitter e;
    e.start(&d, storage, 64, 1);
    for (int i = 0; i < 60; i++)
        e.step({}, true);
    CHECK(e.alive() == 7);
    CHECK(ParticleEmitter::capacityWanted(d) == 15);
}

TEST(particle_lives_its_lifetime)
{
    const ParticleLayerData d = burstOf(1);
    ParticleEmitter e;
    e.start(&d, storage, 64, 1);
    e.step({}, true);
    CHECK(e.particles()[0].ageStep == 1092); // 65536 / 60
    for (int i = 0; i < 60; i++)
        e.step({}, false);
    CHECK(e.alive() == 1); // age 60 x 1092 = 65520
    e.step({}, false);
    CHECK(e.alive() == 0);
}

TEST(particle_falls_with_gravity_and_slows_with_drag)
{
    ParticleLayerData d = burstOf(1);
    d.gravity = {0, fx12(-9.8), 0};
    ParticleEmitter e;
    e.start(&d, storage, 64, 1);
    e.step({}, true);
    e.step({}, false);
    CHECK(e.particles()[0].velocity.y.raw() == -669); // -9.8 x 4096 / 60
    CHECK(e.particles()[0].position.y.raw() == -11);  // -669 / 60

    ParticleLayerData slow = burstOf(1);
    slow.direction = Vector3::RIGHT;
    slow.speed = 6;
    slow.drag = 6; // 10% a frame
    e.start(&slow, storage, 64, 1);
    e.step({}, true);
    CHECK(e.particles()[0].velocity.x == fx12(6));
    e.step({}, false);
    CHECK(within(e.particles()[0].velocity.x.raw(), 6 * 4096 * 9 / 10, 8));
}

TEST(particle_dead_leave_the_living_in_order)
{
    ParticleLayerData d;
    d.rate = 60; // one a frame
    d.lifetime = fx12::fromRaw(4096 / 10); // 6 frames
    ParticleEmitter e;
    e.start(&d, storage, 64, 1);
    for (int i = 0; i < 20; i++)
        e.step({}, true);
    CHECK(e.alive() >= 6 && e.alive() <= 8);
    for (int i = 1; i < e.alive(); i++)
        CHECK(e.particles()[i - 1].ticks > e.particles()[i].ticks); // oldest first
    CHECK(e.particles()[e.alive() - 1].ticks == 0);
}

TEST(particle_full_layer_replaces_its_oldest)
{
    ParticleLayerData d;
    d.rate = 60;
    d.lifetime = 10;
    ParticleEmitter e;
    e.start(&d, storage, 8, 1);
    for (int i = 0; i < 20; i++)
        e.step({}, true);
    CHECK(e.alive() == 8);
    CHECK(e.particles()[0].ticks == 7); // the 8 newest remain
    CHECK(e.particles()[7].ticks == 0);

    const ParticleLayerData big = burstOf(40);
    e.start(&big, storage, 32, 1);
    e.step({}, true);
    CHECK(e.alive() == 32);

    e.start(&big, nullptr, 0, 1); // no room at all: nothing, no panic
    e.step({}, true);
    CHECK(e.alive() == 0);
}

TEST(particle_emission_scale_and_speed_scale)
{
    ParticleLayerData d = burstOf(10);
    d.speed = 2;
    ParticleEmitter e;
    e.start(&d, storage, 64, 1);
    e.overrides.emissionScale = fx12(1) / 2;
    e.overrides.speedScale = 3;
    e.step({}, true);
    CHECK(e.alive() == 5);
    CHECK((e.particles()[0].velocity == Vector3{0, 6, 0}));
}

// --- Shapes ------------------------------------------------------------------------------------

TEST(particle_ring_is_born_on_its_circle)
{
    ParticleLayerData d = burstOf(50);
    d.shape = ParticleShape::Ring;
    d.radius = 2;
    d.surfaceOnly = true;
    d.radialSpeed = 1;
    ParticleEmitter e;
    e.start(&d, storage, 64, 3);
    e.step({}, true);
    for (int i = 0; i < e.alive(); i++)
    {
        const Particle &p = e.particles()[i];
        CHECK(p.position.y == 0);
        CHECK(within(p.position.length().raw(), 2 * 4096, 8));
        CHECK(within(p.velocity.length().raw(), 4096, 8)); // radially out at radialSpeed
        CHECK(p.velocity.dot(p.position) > 0);
    }
}

TEST(particle_sphere_and_line_stay_inside)
{
    ParticleLayerData d = burstOf(100);
    d.shape = ParticleShape::Sphere;
    d.radius = fx12(1) / 2;
    ParticleEmitter e;
    e.start(&d, storage, 128, 5);
    e.step({}, true);
    for (int i = 0; i < e.alive(); i++)
        CHECK(e.particles()[i].position.length().raw() <= 2048 + 4);

    d.shape = ParticleShape::Line;
    d.lineEnd = {4, 0, 0};
    e.start(&d, storage, 128, 5);
    e.step({}, true);
    for (int i = 0; i < e.alive(); i++)
    {
        const Vector3 p = e.particles()[i].position;
        CHECK(p.x >= 0 && p.x <= 4 && p.y == 0 && p.z == 0);
    }
}

TEST(particle_cone_keeps_within_its_spread)
{
    ParticleLayerData d = burstOf(100);
    d.direction = Vector3::BACK;
    d.spread = 2731; // 30 degrees
    d.speed = 1;
    ParticleEmitter e;
    e.start(&d, storage, 128, 9);
    e.step({}, true);
    int wide = 0;
    for (int i = 0; i < e.alive(); i++)
    {
        const Vector3 v = e.particles()[i].velocity;
        CHECK(within(v.length().raw(), 4096, 8));
        CHECK(v.z.raw() >= 3547 - 8); // cos 30 degrees
        if (v.z.raw() < 3900)
            wide++;
    }
    CHECK(wide > 20); // not all straight ahead
}

TEST(particle_births_follow_the_spawn_transform)
{
    ParticleLayerData d = burstOf(1);
    d.speed = 1;
    ParticleEmitter e;
    e.start(&d, storage, 8, 1);
    Transform3D at;
    at.origin = {3, 0, -2};
    at = at.rotatedLocal(Vector3::BACK, 8192); // up turns to the left
    e.step(at, true);
    CHECK(e.particles()[0].position == at.origin);
    CHECK(within(e.particles()[0].velocity.x.raw(), -4096, 2));
    CHECK(within(e.particles()[0].velocity.y.raw(), 0, 2));
}

// --- Look --------------------------------------------------------------------------------------

TEST(particle_tint_and_frames)
{
    ParticleLayerData d = burstOf(1);
    d.colour = ParticleCurve::constant(0x7FFF);
    d.frameCount = 4;
    ParticleEmitter e;
    e.start(&d, storage, 8, 1);
    e.step({}, true);
    e.overrides.tint = 31 | (15 << 5); // red, half green
    const uint16_t c = e.colourOf(e.particles()[0]);
    CHECK((c & 31) == 31);
    CHECK(((c >> 5) & 31) == 15);
    CHECK((c >> 10) == 0);

    CHECK(e.frameOf(e.particles()[0]) == 0); // once over the lifetime
    for (int i = 0; i < 30; i++)
        e.step({}, false);
    CHECK(e.frameOf(e.particles()[0]) == 1 || e.frameOf(e.particles()[0]) == 2);

    d.frameRate = 10; // 10 frames a second: one every 6 frames, looping
    e.start(&d, storage, 8, 1);
    e.step({}, true);
    for (int i = 0; i < 6 * 5; i++)
        e.step({}, false);
    CHECK(e.frameOf(e.particles()[0]) == 1); // 5 frames on, of 4
}

// --- Pool --------------------------------------------------------------------------------------

TEST(particle_pool_hands_out_runs_of_blocks)
{
    ParticlePool pool;
    pool.init(storage, 256); // 8 blocks
    CHECK(pool.blocks() == 8);
    const ParticlePool::Run a = pool.take(40); // 2 blocks
    CHECK(a.capacity == 64 && a.particles == storage);
    const ParticlePool::Run b = pool.take(100); // 4 blocks
    CHECK(b.capacity == 128 && b.particles == storage + 64);
    pool.give(a);
    const ParticlePool::Run c = pool.take(96); // 3 wanted: the 2 freed and the last 2 are shorter
    CHECK(c.capacity == 64 && c.particles == storage);
    const ParticlePool::Run d = pool.take(64);
    CHECK(d.capacity == 64 && d.particles == storage + 192);
    CHECK(pool.blocksInUse() == 8);
    CHECK(pool.take(1).capacity == 0);
    pool.give(b);
    pool.give(c);
    pool.give(d);
    CHECK(pool.blocksInUse() == 0);
}
