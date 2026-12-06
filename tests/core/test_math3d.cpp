// Run-time tests for the 3D maths (core/math: Vector3 .. Projection): accuracy sweeps against double
// precision, and the panics. The exact cases are compile-time tests in duality/core/tests.cpp.

#include "duality/core/math/geometry/aabb.h"
#include "duality/core/math/geometry/frustum.h"
#include "duality/core/math/geometry/plane.h"
#include "duality/core/math/linalg/basis.h"
#include "duality/core/math/linalg/projection.h"
#include "duality/core/math/linalg/quaternion.h"
#include "duality/core/math/linalg/transform3d.h"
#include "duality/core/math/scalar/trig.h"
#include "tests/check.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>

namespace {

constexpr double TWO_PI = 6.28318530717958647692;

struct Lcg // deterministic pseudo-random numbers
{
    uint32_t state = 777;
    uint32_t next() { return state = state * 1664525u + 1013904223u; }
    int range(int lo, int hi) { return lo + int(next() % uint32_t(hi - lo + 1)); }
    fx12 fx(double lo, double hi) { return fx12::fromRaw(range(int(lo * 4096), int(hi * 4096))); }
    Vector3 vector(double extent) { return {fx(-extent, extent), fx(-extent, extent), fx(-extent, extent)}; }
    Vector3 unitVector()
    {
        Vector3 v;
        do
            v = vector(1);
        while (v.lengthSquared() < 0.1_fx);
        return v.normalized();
    }
};

double toDouble(fx12 v) { return v.raw() / 4096.0; }

// Largest difference between two vectors' components, in units.
double vectorError(Vector3 a, Vector3 b)
{
    return std::max({std::abs(toDouble(a.x - b.x)), std::abs(toDouble(a.y - b.y)), std::abs(toDouble(a.z - b.z))});
}

double basisError(const Basis &a, const Basis &b)
{
    return std::max({vectorError(a.x, b.x), vectorError(a.y, b.y), vectorError(a.z, b.z)});
}

// Distance between two binary-radian angles, the short way round.
int angleError(int a, int b)
{
    const int d = (a - b) & 0x7FFF;
    return std::min(d, 0x8000 - d);
}

} // namespace

TEST(atan2_is_within_one_binary_radian_all_round)
{
    int worst = 0;
    for (int angle = 0; angle < 32768; angle += 3)
    {
        const double radians = TWO_PI * angle / 32768.0;
        const fx12 x = fx12::fromRaw(int(std::lround(std::cos(radians) * 300 * 4096)));
        const fx12 y = fx12::fromRaw(int(std::lround(std::sin(radians) * 300 * 4096)));
        worst = std::max(worst, angleError(atan2Fx(y, x), angle));
    }
    CHECK(worst <= 1); // 0.011 degrees
}

TEST(asin_and_acos_match_the_library)
{
    int worst = 0;
    for (int raw = -4096; raw <= 4096; raw++)
    {
        const double v = raw / 4096.0;
        worst = std::max(worst, std::abs(asinFx(fx12::fromRaw(raw)) - int(std::lround(std::asin(v) * 32768 / TWO_PI))));
        worst = std::max(worst, std::abs(acosFx(fx12::fromRaw(raw)) - int(std::lround(std::acos(v) * 32768 / TWO_PI))));
    }
    // Near +-1 one fx12 step of v moves the angle by up to 1.3 degrees (asin is steep there), so the
    // error is bounded by the input's own precision, not the method's.
    CHECK(worst <= 130);
    CHECK(asinFx(0.5_fx) >= 2730 && asinFx(0.5_fx) <= 2731);
}

TEST(euler_angles_survive_a_round_trip_through_a_basis)
{
    Lcg rng;
    double worst = 0;
    for (int i = 0; i < 2000; i++)
    {
        const EulerAngles e{rng.range(-7800, 7800), rng.range(-16384, 16383), rng.range(-16384, 16383)}; // pitch off the poles
        const Basis b = Basis::fromEuler(e);
        worst = std::max(worst, basisError(Basis::fromEuler(b.getEuler()), b));
    }
    CHECK(worst < 0.01);
}

TEST(quaternions_and_bases_turn_vectors_alike)
{
    Lcg rng;
    double worstTurn = 0, worstRoundTrip = 0;
    for (int i = 0; i < 2000; i++)
    {
        const Vector3 axis = rng.unitVector();
        const int angle = rng.range(-32768, 32767);
        const Quaternion q = Quaternion::fromAxisAngle(axis, angle);
        const Basis b = Basis::fromAxisAngle(axis, angle);
        const Vector3 v = rng.vector(4);
        worstTurn = std::max(worstTurn, vectorError(q * v, b * v));
        worstRoundTrip = std::max(worstRoundTrip, basisError(Basis::fromQuaternion(b.getRotationQuaternion()), b));
    }
    // Unit quantities in fx12 carry 1/4096 per component, so a rotation is good to ~0.1 %: up to
    // 0.007 for these vectors (6.9 units at most), twice that between two methods.
    CHECK(worstTurn < 0.015);
    CHECK(worstRoundTrip < 0.005);
}

TEST(products_of_quaternions_compose_rotations)
{
    const Quaternion yaw = Quaternion::fromAxisAngle(Vector3::UP, 8192), pitch = Quaternion::fromAxisAngle(Vector3::RIGHT, 8192);
    const Basis expected = Basis::fromAxisAngle(Vector3::UP, 8192) * Basis::fromAxisAngle(Vector3::RIGHT, 8192);
    CHECK(basisError(Basis::fromQuaternion(yaw * pitch), expected) < 0.002);
    CHECK(vectorError((yaw * yaw.inverse()) * Vector3{1, 2, 3}, Vector3{1, 2, 3}) < 0.002);
}

TEST(slerp_turns_at_constant_speed)
{
    const Quaternion from{}, to = Quaternion::fromAxisAngle(Vector3::UP, 8192); // 90 degrees about y
    for (int step = 0; step <= 8; step++)
    {
        const fx12 weight = fx12::fromRaw(step * 512);
        const Quaternion q = from.slerp(to, weight);
        CHECK(angleError(q.getAngle(), step * 1024) <= 8); // 0.09 degrees
        CHECK(vectorError(q.getAxis(), Vector3::UP) < 0.01 || step == 0);
    }
    // The shorter way round: -to is the same rotation.
    const Quaternion negated{-to.x, -to.y, -to.z, -to.w};
    CHECK(angleError(from.slerp(negated, 0.5_fx).getAngle(), 4096) <= 8);
}

TEST(affine_inverse_undoes_a_transform)
{
    Lcg rng;
    double worst = 0;
    for (int i = 0; i < 2000; i++)
    {
        const EulerAngles e{rng.range(-32768, 32767), rng.range(-32768, 32767), rng.range(-32768, 32767)};
        const Vector3 scale{rng.fx(0.1, 4), rng.fx(0.1, 4), rng.fx(0.1, 4)};
        const Transform3D t = Transform3D::fromPositionEulerScale(rng.vector(100), e, scale);
        const Vector3 p = rng.vector(10);
        worst = std::max(worst, vectorError(t.affineInverse() * (t * p), p));
    }
    CHECK(worst < 0.05); // 5 cm after a scale as small as 0.1 and positions up to 100 m
}

TEST(rigid_inverse_matches_affine_inverse)
{
    const Transform3D t = Transform3D::fromPositionEulerScale({3, -2, 7}, {1000, -5000, 300}, Vector3::ONE);
    const Vector3 p{4, 5, -6};
    CHECK(vectorError(t.inverse() * p, t.affineInverse() * p) < 0.012); // ~0.1 % of the 12 m result
}

TEST(transforms_compose_like_applying_in_turn)
{
    Lcg rng;
    double worst = 0;
    for (int i = 0; i < 1000; i++)
    {
        const Transform3D a = Transform3D::fromPositionEulerScale(rng.vector(20), {rng.range(0, 32767), rng.range(0, 32767), 0}, Vector3::ONE);
        const Transform3D b = Transform3D::fromPositionEulerScale(rng.vector(20), {0, rng.range(0, 32767), rng.range(0, 32767)}, {2, 2, 2});
        const Vector3 p = rng.vector(5);
        worst = std::max(worst, vectorError((a * b) * p, a * (b * p)));
    }
    CHECK(worst < 0.01);
}

TEST(interpolate_with_blends_position_rotation_and_scale)
{
    const Transform3D from{}, to = Transform3D::fromPositionEulerScale({4, 0, 0}, {0, 8192, 0}, {3, 3, 3});
    const Transform3D half = from.interpolateWith(to, 0.5_fx);
    CHECK(vectorError(half.origin, {2, 0, 0}) < 0.002);
    CHECK(vectorError(half.basis.getScale(), {2, 2, 2}) < 0.01);
    CHECK(angleError(half.basis.getEuler().y, 4096) <= 16);
    CHECK(basisError(from.interpolateWith(to, 1).basis, to.basis) < 0.01);
}

TEST(perspective_projection_matches_doubles)
{
    // 70 degrees, the DS's 4:3, 0.5 m to 100 m.
    const int fovY = 6372;
    const Projection p = Projection::createPerspective(fovY, fx12::fromRaw(4096 * 4 / 3), 0.5_fx, 100);
    const double cot = 1 / std::tan(TWO_PI * fovY / 32768 / 2);
    Lcg rng;
    double worstXY = 0;
    for (int i = 0; i < 2000; i++)
    {
        const Vector3 v{rng.fx(-10, 10), rng.fx(-10, 10), rng.fx(-50, -1)};
        const Vector3 ndc = p.projectPoint(v);
        const double depth = -toDouble(v.z);
        worstXY = std::max(worstXY, std::abs(toDouble(ndc.x) - toDouble(v.x) * cot * 0.75 / depth));
        worstXY = std::max(worstXY, std::abs(toDouble(ndc.y) - toDouble(v.y) * cot / depth));
    }
    CHECK(worstXY < 0.005); // a fifth of a pixel at 256 wide
}

TEST(frustum_planes_agree_with_projecting)
{
    // A camera at (5, 2, 8) looking at the origin: a point is in view when its projection lies in
    // -1..1 on every axis. Points within 1 % of an edge are skipped (both sides round).
    const Transform3D camera = Transform3D::lookingAtFrom({5, 2, 8}, {});
    const Projection p = Projection::createPerspective(6372, fx12::fromRaw(4096 * 4 / 3), 0.5_fx, 40);
    const Frustum frustum = Frustum::fromCamera(p, camera);
    const Projection clip = p * Projection::fromTransform3D(camera.inverse());
    Lcg rng;
    int checked = 0, disagreed = 0, inside = 0;
    for (int i = 0; i < 4000; i++)
    {
        const Vector3 world = rng.vector(20);
        const Vector4 c = clip * Vector4{world.x, world.y, world.z, 1};
        if (c.w <= 0.6_fx) // behind or right at the camera: inside is decided by the near plane alone
            continue;
        const double w = toDouble(c.w);
        const double edge = std::max({std::abs(toDouble(c.x)) / w, std::abs(toDouble(c.y)) / w, std::abs(toDouble(c.z)) / w});
        if (std::abs(edge - 1) < 0.01)
            continue;
        checked++;
        inside += edge < 1;
        disagreed += frustum.isPointInside(world) != (edge < 1);
    }
    CHECK(checked > 2000 && inside > 100);
    CHECK(disagreed == 0);
}

TEST(box_culling_never_drops_a_visible_box)
{
    const Transform3D camera = Transform3D::lookingAtFrom({0, 3, 10}, {0, 0, 0});
    const Frustum frustum = Frustum::fromCamera(Projection::createPerspective(6372, fx12::fromRaw(5461), 0.5_fx, 30), camera);
    Lcg rng;
    int culled = 0;
    for (int i = 0; i < 2000; i++)
    {
        const AABB box{rng.vector(25), {rng.fx(0.1, 3), rng.fx(0.1, 3), rng.fx(0.1, 3)}};
        if (!frustum.isBoxOutside(box))
            continue;
        culled++;
        // A culled box has no corner or centre in view.
        const Vector3 e = box.end();
        for (int corner = 0; corner < 8; corner++)
            CHECK(!frustum.isPointInside({corner & 1 ? e.x : box.position.x, corner & 2 ? e.y : box.position.y, corner & 4 ? e.z : box.position.z}));
        CHECK(!frustum.isPointInside(box.getCenter()));
    }
    CHECK(culled > 500);
}

TEST(boxes_that_only_touch_do_not_intersect)
{
    const AABB box{{0, 0, 0}, {2, 2, 2}};
    CHECK(box.intersects({{1, 1, 1}, {2, 2, 2}}));
    CHECK(box.intersects({{-1, -1, -1}, {4, 4, 4}})); // holds it
    CHECK(!box.intersects({{2, 0, 0}, {1, 1, 1}}));   // shares a face
    CHECK(!box.intersects({{1, 1, 3}, {1, 1, 1}}));   // overlaps on x and y only
    CHECK((box.grow(0.5_fx) == AABB{{-0.5_fx, -0.5_fx, -0.5_fx}, {3, 3, 3}}));
    CHECK(box.grow(0.5_fx).intersects({{2, 0, 0}, {1, 1, 1}}));
}

TEST(planes_from_points_hold_the_points)
{
    // Godot's winding: seen from above, (0,2,0) -> (1,2,0) -> (0,2,1) is clockwise, so the normal is +y.
    CHECK((Plane::fromPoints({0, 2, 0}, {1, 2, 0}, {0, 2, 1}) == Plane{{0, 1, 0}, 2}));
    const Plane p = Plane::fromNormalAndPoint({0, 0, 1}, {3, 4, 5});
    CHECK(p.d == 5 && p.distanceTo({0, 0, 7}) == 2);
    Lcg rng;
    double worst = 0;
    for (int i = 0; i < 1000; i++)
    {
        const Vector3 a = rng.vector(10), b = rng.vector(10), c = rng.vector(10);
        if ((a - c).cross(a - b).lengthSquared() < 1)
            continue; // nearly in a line: no well-defined plane
        const Plane q = Plane::fromPoints(a, b, c);
        for (Vector3 v : {a, b, c})
            worst = std::max(worst, std::abs(toDouble(q.distanceTo(v))));
    }
    CHECK(worst < 0.02); // the unit normal's rounding times the points' distance from the origin
}

TEST(translated_local_moves_along_the_transforms_own_axes)
{
    const Transform3D t = Transform3D::fromPositionEulerScale({3, -2, 7}, {0, 8192, 0}, {2, 2, 2}); // a quarter turn
    const Vector3 offset{1, 0, 0};
    const Transform3D moved = t.translatedLocal(offset);
    CHECK(moved.basis == t.basis && moved.origin == t * offset);
    CHECK(t.translated(offset).origin == t.origin + offset); // the parent's axes, for contrast
    CHECK(vectorError(moved.origin - t.origin, offset) > 1);   // the turn sent +x elsewhere
}

TEST(matrix_words_are_in_the_hardware_order)
{
    const Transform3D t = Transform3D::fromPositionEulerScale({1, 2, 3}, {0, 8192, 0}, Vector3::ONE);
    const GxMatrix4x3 m = t.toGx();
    // Row 1 of the hardware matrix is where +x goes (our column x): yaw +90 sends right to forward (-z).
    CHECK(m.words[0] == 0 && m.words[1] == 0 && m.words[2] == -4096);
    CHECK(m.words[9] == 4096 && m.words[10] == 8192 && m.words[11] == 12288);
}

TEST(degenerate_3d_maths_panics)
{
    CHECK_PANICS(Basis::fromScale({1, 0, 1}).inverse());
    CHECK_PANICS(Basis::lookingAt(Vector3::ZERO));
    CHECK_PANICS(Basis::lookingAt(Vector3::UP, Vector3::UP));
    CHECK_PANICS(Projection::createPerspective(6372, 1, 0, 10));
    const Vector3 big{600, 600, 600};
    CHECK_PANICS(big.lengthSquared());
}
