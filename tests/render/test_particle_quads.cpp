// Particles drawn as quads (3D-21): where the corners land (camera-facing, stretched, flat on the ground),
// which particles are left out, polygon IDs taken in turn, alpha levels grouped into few BEGINs, and the
// words each costs. Drawn through the PC's geometry engine with an orthogonal camera 4 x 3 units.

#include "duality/core/math/linalg/projection.h"
#include "duality/platform/three_d/geometry_list.h"
#include "duality/platform/pc/ds_display/geometry_engine.h"
#include "duality/render/3d/particles/particle_quads.h"
#include "tests/check.h"

#include <cstdio>
#include <cstdlib>

namespace {

bool within(int a, int b, int tolerance) { return std::abs(a - b) <= tolerance; }

Particle storage[64];

struct Drawn
{
    uint32_t words[8192];
    GeometryList list{words, 8192};
    GeometryEngine engine;
    ParticleQuadCounts counts;

    const PolygonList &draw(ParticleEmitter &e, const Transform3D &toView = {})
    {
        list.clear();
        list.matrixMode(GxMatrixMode::Projection);
        list.matrixLoad(Projection::createOrthogonal(-2, 2, fx12(-1.5), fx12(1.5), fx12(1) / 10, 10).toGx());
        counts = particle_quads::write(e, toView, ParticleTexture{}, false, list);
        list.finish(GxSwap{});
        engine.run(list);
        return engine.polygons();
    }
};

// One particle at `at`, moving at `velocity` (no gravity), drawn after one step.
ParticleEmitter one(ParticleLayerData &d, Vector3 at, Vector3 velocity = {})
{
    d.burst = 1;
    d.size = ParticleCurve::constant(fx12(1).raw() / 2);
    ParticleEmitter e;
    e.start(&d, storage, 64, 1);
    e.step(Transform3D{Basis{}, at}, true);
    e.storage()[0].velocity = velocity;
    return e;
}

} // namespace

static_assert(particle_quads::alphaLevel(1) == 0 && particle_quads::alphaLevel(2) == 1);
static_assert(particle_quads::levelAlpha(particle_quads::alphaLevel(31)) == 31);
static_assert(particle_quads::levelAlpha(particle_quads::alphaLevel(16)) == 19);

TEST(particle_quad_faces_the_camera)
{
    ParticleLayerData d;
    ParticleEmitter e = one(d, {0, 0, -2});
    static Drawn drawn;
    const PolygonList &p = drawn.draw(e);
    CHECK(p.polygonCount == 1);
    // The square 0.5 wide: x 112 .. 144 (128 +- 0.25 x 64), y 80 .. 112 (96 -+ 0.25 x 64).
    const GxScreenVertex &topLeft = p.vertices[p.polygons[0].vertices[0]];
    CHECK(within(topLeft.x, 112, 1) && within(topLeft.y, 80, 1));
    const GxScreenVertex &bottomRight = p.vertices[p.polygons[0].vertices[2]];
    CHECK(within(bottomRight.x, 144, 1) && within(bottomRight.y, 112, 1));
    CHECK(drawn.counts.quads == 1 && drawn.counts.begins == 1);
    std::printf("  particle quads: one camera-facing quad, %d words with its setup\n", drawn.counts.words);
}

TEST(particle_quad_follows_the_view)
{
    // The camera 1 unit to the right of the world's origin: the particle at 0 shows 1 unit left.
    ParticleLayerData d;
    ParticleEmitter e = one(d, {0, 0, -2});
    static Drawn drawn;
    const PolygonList &p = drawn.draw(e, Transform3D{Basis{}, {-1, 0, 0}});
    CHECK(p.polygonCount == 1);
    CHECK(within(p.vertices[p.polygons[0].vertices[0]].x, 112 - 64, 1));
}

TEST(particle_quad_left_out_behind_the_camera)
{
    ParticleLayerData d;
    ParticleEmitter e = one(d, {0, 0, 1});
    static Drawn drawn;
    drawn.draw(e);
    CHECK(drawn.counts.quads == 0 && drawn.counts.leftOut == 1);
}

TEST(particle_quad_stretches_along_its_velocity)
{
    ParticleLayerData d;
    d.align = ParticleAlign::Velocity;
    d.stretch = fx12(1) / 4; // + 0.25 per m/s
    ParticleEmitter e = one(d, {0, 0, -2}, {2, 0, 0});
    static Drawn drawn;
    const PolygonList &p = drawn.draw(e);
    CHECK(p.polygonCount == 1);
    int left = 256, right = 0, top = 192, bottom = 0;
    for (int k = 0; k < p.polygons[0].vertexCount; k++)
    {
        const GxScreenVertex &v = p.vertices[p.polygons[0].vertices[k]];
        left = v.x < left ? v.x : left;
        right = v.x > right ? v.x : right;
        top = v.y < top ? v.y : top;
        bottom = v.y > bottom ? v.y : bottom;
    }
    CHECK(within(right - left, 64, 2)); // 0.5 + 0.25 x 2 = 1 unit along x
    CHECK(within(bottom - top, 32, 2)); // 0.5 across
}

TEST(particle_quad_lies_on_the_ground)
{
    // Seen from straight above (the view turned so the world's -y is its -z), a ground square is whole.
    ParticleLayerData d;
    d.align = ParticleAlign::Ground;
    ParticleEmitter e = one(d, {0, -2, 0});
    static Drawn drawn;
    const Transform3D lookDown{Basis::fromAxisAngle(Vector3::RIGHT, 8192), {}};
    const PolygonList &p = drawn.draw(e, lookDown);
    CHECK(p.polygonCount == 1);
    const GxScreenVertex &a = p.vertices[p.polygons[0].vertices[0]];
    const GxScreenVertex &c = p.vertices[p.polygons[0].vertices[2]];
    CHECK(within(std::abs(c.x - a.x), 32, 1) && within(std::abs(c.y - a.y), 32, 1));

    // Seen edge-on (the identity view looks along the ground) it has no area: nothing drawn.
    drawn.draw(e);
    CHECK(drawn.engine.polygons().polygonCount == 0);
}

TEST(particle_quads_take_ids_in_turn)
{
    ParticleLayerData d;
    d.burst = 6;
    d.shape = ParticleShape::Sphere;
    d.radius = fx12(1) / 2;
    d.idFirst = 60;
    d.idLast = 63;
    d.alpha = ParticleCurve::constant(20);
    ParticleEmitter e;
    e.start(&d, storage, 64, 1);
    e.step(Transform3D{Basis{}, {0, 0, -3}}, true);
    static Drawn drawn;
    const PolygonList &p = drawn.draw(e);
    CHECK(p.polygonCount == 6);
    const int expected[6] = {60, 61, 62, 63, 60, 61};
    for (int i = 0; i < 6 && i < p.polygonCount; i++)
    {
        CHECK(int(p.polygons[i].attributes >> 24 & 63) == expected[i]);
        CHECK(int(p.polygons[i].attributes >> 16 & 31) == 20);
    }
    CHECK(drawn.counts.begins == 6);
    std::printf("  particle quads: 6 with IDs in turn, %d words\n", drawn.counts.words);
}

TEST(particle_quads_with_one_id_group_their_alphas)
{
    ParticleLayerData d;
    d.rate = 60;
    d.lifetime = fx12(1) / 2; // 30 frames
    d.shape = ParticleShape::Sphere;
    d.radius = fx12(1) / 2;
    d.idFirst = d.idLast = 50;
    d.alpha = ParticleCurve::fromKeys({{0, 31}, {65535, 0}});
    ParticleEmitter e;
    e.start(&d, storage, 64, 1);
    for (int i = 0; i < 40; i++)
        e.step(Transform3D{Basis{}, {0, 0, -3}}, true);
    static Drawn drawn;
    const PolygonList &p = drawn.draw(e);
    CHECK(e.alive() >= 29);
    CHECK(drawn.counts.begins == 8);
    CHECK(drawn.counts.quads + drawn.counts.leftOut == e.alive());
    int lastAlpha = 0;
    for (int i = 0; i < p.polygonCount; i++)
    {
        const int alpha = int(p.polygons[i].attributes >> 16 & 31);
        CHECK(int(p.polygons[i].attributes >> 24 & 63) == 50);
        CHECK(alpha >= lastAlpha); // faintest first
        lastAlpha = alpha;
    }
    std::printf("  particle quads: %d grouped by alpha, %d BEGINs, %d words\n", drawn.counts.quads,
                drawn.counts.begins, drawn.counts.words);
}

TEST(particle_quads_stop_when_the_list_is_full)
{
    ParticleLayerData d;
    d.burst = 10;
    ParticleEmitter e;
    e.start(&d, storage, 64, 1);
    e.step(Transform3D{Basis{}, {0, 0, -3}}, true);
    uint32_t words[64];
    GeometryList list{words, 64};
    const ParticleQuadCounts c = particle_quads::write(e, {}, ParticleTexture{}, false, list);
    CHECK(c.quads > 0 && c.quads < 10);
    CHECK(c.quads + c.leftOut == 10);
}
