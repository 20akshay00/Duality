// Compile-time unit tests for duality/core.
//
// This file contains no run-time code. It is compiled on every build, and the
// compiler evaluates each static_assert; if one is false, the build fails.
// Only code that can run at compile time (constexpr, no hardware calls) can be
// tested this way. Run-time tests come with the PC host.

#include "duality/core/hash.h"
#include "duality/core/math/fixed.h"
#include "duality/core/math/scalar.h"
#include "duality/core/math/transform.h"
#include "duality/core/math/trig.h"
#include "duality/core/math/vector2.h"

// --- Scalar helpers -----------------------------------------------------------

static_assert(floorDiv(15, 8) == 1 && floorDiv(-1, 8) == -1 && floorDiv(-8, 8) == -1 && floorDiv(-9, 8) == -2);
static_assert(squared(-7) == 49);
static_assert(pow2Fx(0_fx) == 1_fx && pow2Fx(-1_fx) == 0.5_fx && pow2Fx(-10_fx) == fx12::fromRaw(4));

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

// --- Name hashing (FNV-1a, reference values) ---------------------------------------
static_assert(core::hashName("") == 0x811c9dc5u);  // empty string: the offset basis
static_assert(core::hashName("a") == 0xe40c292cu); // published FNV-1a test vector
static_assert(core::hashName("sun/ring", 3) == core::hashName("sun")); // prefix form
static_assert(core::hashName("Node2D") != core::hashName("Node2d"));   // case-sensitive
