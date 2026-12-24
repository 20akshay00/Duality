// Compile-time unit tests for duality/core.
//
// This file contains no run-time code. It is compiled on every build, and the
// compiler evaluates each static_assert; if one is false, the build fails.
// Only code that can run at compile time (constexpr, no hardware calls) can be
// tested this way. Run-time tests come with the PC host.

#include "duality/core/color.h"
#include "duality/core/hash.h"
#include "duality/core/math/geometry/frustum.h"
#include "duality/core/math/linalg/basis.h"
#include "duality/core/math/linalg/projection.h"
#include "duality/core/math/linalg/transform.h"
#include "duality/core/math/linalg/transform3d.h"
#include "duality/core/math/linalg/vector2.h"
#include "duality/core/math/scalar/fixed.h"
#include "duality/core/math/scalar/scalar.h"
#include "duality/core/math/scalar/trig.h"

// --- Scalar helpers -----------------------------------------------------------

static_assert(floorDiv(15, 8) == 1 && floorDiv(-1, 8) == -1 && floorDiv(-8, 8) == -1 && floorDiv(-9, 8) == -2);
static_assert(squared(-7) == 49);
static_assert(pow2Fx(0_fx) == 1_fx && pow2Fx(-1_fx) == 0.5_fx && pow2Fx(-10_fx) == fx12::fromRaw(4));

// --- Colour divisions (core/color.h) --------------------------------------------

constexpr bool divisionsExact()
{
    for (int n = 0; n <= 62 * 62 + 15; n++)
        if (div31(n) != n / 31)
            return false;
    for (int n = 0; n <= 255 * 255 + 127; n++)
        if (div255(n) != n / 255)
            return false;
    return true;
}
static_assert(divisionsExact());
// White leaves a plain colour as it is, on either side; a boosted one is evened out as before.
static_assert(Color::white() * Color(0x1234, 40) == Color(0x1234, 40) && Color(0x1234, 40) * Color::white() == Color(0x1234, 40));
static_assert(Color(rgb15(10, 10, 10), 255, rgb15(5, 0, 0)) * Color::white() == Color(rgb15(15, 10, 10)));

// --- Trig --------------------------------------------------------------------

static_assert(sinFx(0) == 0 && cosFx(0) == 1);
static_assert(sinFx(8192) == 1 && cosFx(8192) == 0);    // 90 degrees
static_assert(sinFx(16384) == 0 && cosFx(16384) == -1); // 180 degrees
static_assert(sinFx(24576) == -1);                      // 270 degrees
static_assert(sinFx(32768 + 8192) == 1);                // angles wrap
static_assert(sinFx(-8192) == -1);                      // negative angles
static_assert(sinFx(4096) == 0.70710678_fx || sinFx(4096) == fx12::fromRaw(2896)); // 45 deg, within 1 step
static_assert(Vector2{10, 0}.rotated(8192) == Vector2{0, 10}); // +x turns to +y (clockwise on screen)

// --- Fixed -------------------------------------------------------------------

static_assert(fx12(1).raw() == 4096);
static_assert(1.5_fx + 1 == 2.5_fx);
static_assert(1.5_fx * 2 == 3_fx);
static_assert(1.5_fx * 1.5_fx == 2.25_fx);
static_assert(3_fx / 2_fx == 1.5_fx);
static_assert(-1.5_fx < 0);
static_assert((-1.5_fx).toInt() == -2);      // floors, like Julia's floor()
static_assert((-1.5_fx).roundToInt() == -1); // rounds half up
static_assert(fx8(1.5_fx).raw() == 384);     // 1.5 * 256

// --- Vector2 --------------------------------------------------------------------

static_assert(Vector2{1, 2} + Vector2{3, 4} == Vector2{4, 6});
static_assert(Vector2{1, 2} * 1.5_fx == Vector2{1.5_fx, 3});
static_assert(Vector2{3, 4}.dot(Vector2{2, 1}) == 10);
static_assert(Vector2{3, 4}.length() == 5);
static_assert(Vector2{0, 5}.normalized() == Vector2{0, 1});
static_assert(Vector2{}.normalized() == Vector2{});

// --- Transform2D -------------------------------------------------------------

namespace {
// 90 degrees clockwise (cos = 0, sin = 1), placed at (10, 20).
constexpr Transform2D quarterTurn = Transform2D::make({10, 20}, 0, 1, {1, 1});
// Uniform scale 2 at (3, 4).
constexpr Transform2D doubleScale = Transform2D::make({3, 4}, 1, 0, {2, 2});
} // namespace

static_assert(Transform2D{} * Vector2{5, 7} == Vector2{5, 7});          // identity
static_assert(quarterTurn * Vector2{1, 0} == Vector2{10, 21});          // +x turns to +y (down)
static_assert((quarterTurn * doubleScale) * Vector2{} ==             // composition =
              quarterTurn * (doubleScale * Vector2{}));              //   apply inner, then outer
static_assert(doubleScale.inverse() * (doubleScale * Vector2{5, -7}) == Vector2{5, -7});
static_assert(doubleScale.determinant() == 4);

// --- Inverse trig and square root ---------------------------------------------------

static_assert(atan2Fx(0, 1) == 0 && atan2Fx(1, 1) == 4096 && atan2Fx(1, 0) == 8192);      // 0, 45, 90 degrees
static_assert(atan2Fx(0, -1) == 16384 && atan2Fx(-1, 0) == -8192 && atan2Fx(-1, -1) == -12288);
static_assert(atan2Fx(0, 0) == 0);
static_assert(asinFx(1) == 8192 && asinFx(-1) == -8192 && acosFx(1) == 0 && acosFx(-1) == 16384);
static_assert(asinFx(0.5_fx) >= 2730 && asinFx(0.5_fx) <= 2732); // 30 degrees = 2730.7
static_assert(sqrtFx(4) == 2 && sqrtFx(2_fx).raw() == 5792 && sqrtFx(-1) == 0);

// --- Vector3 --------------------------------------------------------------------------

static_assert(Vector3::RIGHT.cross(Vector3::UP) == Vector3::BACK); // right-handed
static_assert(Vector3::UP.cross(Vector3::BACK) == Vector3::RIGHT);
static_assert(Vector3{1, 2, 3}.dot(Vector3{4, -5, 6}) == 12);
static_assert(Vector3{2, 3, 6}.length() == 7);
static_assert(Vector3{0, 0, -5}.normalized() == Vector3::FORWARD);
static_assert(Vector3{1, 2, 3}.scaledBy(Vector3{2, 0.5_fx, -1}) == Vector3{2, 1, -3});

// --- Basis ------------------------------------------------------------------------------

static_assert(Basis::fromEuler({0, 8192, 0}) * Vector3::FORWARD == Vector3::LEFT); // yaw +90: forward turns left
static_assert(Basis::fromEuler({8192, 0, 0}) * Vector3::FORWARD == Vector3::UP);   // pitch +90: forward turns up
static_assert(Basis::fromEuler({0, 0, 8192}) * Vector3::RIGHT == Vector3::UP);     // roll +90: right turns up
static_assert(Basis::fromAxisAngle(Vector3::UP, 8192) == Basis::fromEuler({0, 8192, 0}));
static_assert(Basis::fromEuler({0, 8192, 0}).getEuler() == EulerAngles{0, 8192, 0});
static_assert(Basis::fromEuler({8192, 0, 0}).getEuler() == EulerAngles{8192, 0, 0}); // straight up: roll reported 0
static_assert(Basis::fromScale({2, 4, 8}).determinant() == 64);
static_assert(Basis::fromScale({2, 4, 8}).inverse() == Basis::fromScale({0.5_fx, 0.25_fx, 0.125_fx}));
static_assert(Basis::fromScale({2, -4, 8}).getScale() == Vector3{-2, -4, -8}); // mirrored: all negative
static_assert(Basis{} == Basis::lookingAt(Vector3::FORWARD));                // already facing -z
static_assert(Basis::lookingAt(Vector3::RIGHT) == Basis::fromEuler({0, -8192, 0}));
static_assert(Basis::fromQuaternion(Quaternion{}) == Basis{});
static_assert(Basis::fromQuaternion(Quaternion{0, 1, 0, 0}) == Basis::fromEuler({0, 16384, 0})); // half turn

// --- Transform3D and the hardware's words --------------------------------------------------

namespace {
constexpr Transform3D turnedAndMoved = Transform3D::fromPositionEulerScale({1, 2, 3}, {0, 8192, 0}, {2, 2, 2});
} // namespace

static_assert(turnedAndMoved * Vector3::FORWARD == Vector3{-1, 2, 3}); // scaled 2, turned left, moved
static_assert(turnedAndMoved.affineInverse() * (turnedAndMoved * Vector3{5, -6, 7}) == Vector3{5, -6, 7});
static_assert((turnedAndMoved * turnedAndMoved.affineInverse()) == Transform3D{});
static_assert(Transform3D::lookingAtFrom({0, 0, 5}, {}).inverse() * Vector3{} == Vector3{0, 0, -5}); // view space
static_assert(Transform3D{{}, {1, 2, 3}}.toGx() ==
              GxMatrix4x3{{4096, 0, 0, 0, 4096, 0, 0, 0, 4096, 4096, 8192, 12288}}); // the origin last
static_assert(Transform3D{}.rotated(Vector3::UP, 8192).translated({1, 0, 0}) * Vector3::FORWARD == Vector3{0, 0, 0});
static_assert((Transform3D{{}, {0, 0, -2}} * AABB{{-1, -1, -1}, {2, 2, 2}}) == AABB{{-1, -1, -3}, {2, 2, 2}});
static_assert((Transform3D{Basis::fromEuler({0, 8192, 0}), {}} * AABB{{0, 0, 0}, {1, 2, 3}}) == AABB{{0, 0, -1}, {3, 2, 1}});

// --- Projection and the frustum -------------------------------------------------------------

namespace {
// 90 degrees (cot 45 = 1 exactly), square, near 1, far 3.
constexpr Projection rightAnglePerspective = Projection::createPerspective(8192, 1, 1, 3);
constexpr Frustum rightAngleFrustum = Frustum::fromCamera(rightAnglePerspective, Transform3D{});
} // namespace

static_assert(rightAnglePerspective.projectPoint({0, 0, -1}) == Vector3{0, 0, -1}); // the near plane maps to z = -1
static_assert(rightAnglePerspective.projectPoint({0, 0, -3}) == Vector3{0, 0, 1});  // the far plane to z = +1
static_assert(rightAnglePerspective.projectPoint({1, 1, -1}) == Vector3{1, 1, -1}); // a near corner
static_assert(rightAnglePerspective.projectPoint({3, -3, -3}) == Vector3{1, -1, 1}); // a far corner
static_assert(rightAnglePerspective.toGx().words[11] == -4096); // column z's w: the -1 that makes w = -z
// A sky's projection: any distance lands just in front of the far plane, the picture unchanged.
static_assert(rightAnglePerspective.atTheBack().projectPoint({1, 1, -1}) == Vector3{1, 1, fx12::fromRaw(4095)});
static_assert(rightAnglePerspective.atTheBack().projectPoint({30, -30, -30}) == Vector3{1, -1, fx12::fromRaw(4095)});
static_assert(rightAnglePerspective.atTheBack(3) * Vector4{0, 0, -2, 1} == Vector4{0, 0, fx12::fromRaw(6 * 4095), 6});
static_assert(Projection::createOrthogonal(-2, 2, -1, 1, 1, 3).projectPoint({2, 1, -1}) == Vector3{1, 1, -1});
static_assert(Projection::createOrthogonalAspect(2, 2, 1, 3) == Projection::createOrthogonal(-2, 2, -1, 1, 1, 3));
static_assert(Projection::fromTransform3D(turnedAndMoved) * Vector4{0, 0, -1, 1} == Vector4{-1, 2, 3, 1});

static_assert(rightAngleFrustum.isPointInside({0, 0, -2}));
static_assert(!rightAngleFrustum.isPointInside({0, 0, -0.5_fx})); // in front of the near plane
static_assert(!rightAngleFrustum.isPointInside({0, 0, -4}));      // beyond the far plane
static_assert(!rightAngleFrustum.isPointInside({3, 0, -2}));      // off to the right
static_assert(rightAngleFrustum.planes[Frustum::NEAR_SIDE].normal == Vector3::BACK);
static_assert(rightAngleFrustum.isBoxOutside(AABB{{10, 10, 10}, {1, 1, 1}}));
static_assert(!rightAngleFrustum.isBoxOutside(AABB{{-1, -1, -3}, {2, 2, 2}}));
static_assert(!rightAngleFrustum.isBoxOutside(AABB{{1.5_fx, 0, -2}, {1, 1, 1}})); // straddles the right plane
// The same camera moved to x = 10: planes follow it into world space.
static_assert(Frustum::fromCamera(rightAnglePerspective, Transform3D{{}, {10, 0, 0}}).isPointInside({10, 0, -2}));
static_assert(!Frustum::fromCamera(rightAnglePerspective, Transform3D{{}, {10, 0, 0}}).isPointInside({0, 0, -2}));

// --- Name hashing (FNV-1a, reference values) ---------------------------------------
static_assert(core::hashName("") == 0x811c9dc5u);  // empty string: the offset basis
static_assert(core::hashName("a") == 0xe40c292cu); // published FNV-1a test vector
static_assert(core::hashName("sun/ring", 3) == core::hashName("sun")); // prefix form
static_assert(core::hashName("Node2D") != core::hashName("Node2d"));   // case-sensitive
