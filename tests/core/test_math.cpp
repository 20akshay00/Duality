// Run-time tests for core/math: things too big or too float-y for static_assert.

#include "duality/core/math/linalg/transform.h"
#include "duality/core/math/scalar/trig.h"
#include "tests/check.h"

#include <cmath>
#include <cstdint>
#include <algorithm>
#include <cstdlib>

namespace {

constexpr double TWO_PI = 6.28318530717958647692;

// Deterministic pseudo-random numbers (same sequence on every run and platform).
struct Lcg
{
    uint32_t state = 12345;
    uint32_t next() { return state = state * 1664525u + 1013904223u; }
    int range(int lo, int hi) { return lo + int(next() % uint32_t(hi - lo + 1)); }
};

int rawError(fx12 value, double exact) { return std::abs(value.raw() - int(std::lround(exact * 4096.0))); }

} // namespace

TEST(sin_cos_match_exact_values_at_every_angle)
{
    int worst = 0;
    for (int angle = 0; angle < 32768; angle++)
    {
        double radians = TWO_PI * angle / 32768.0;
        worst = std::max(worst, rawError(sinFx(angle), std::sin(radians)));
        worst = std::max(worst, rawError(cosFx(angle), std::cos(radians)));
    }
    CHECK(worst <= 1); // within one fx12 step (1/4096) everywhere
}

TEST(division_truncates_toward_zero_like_the_hardware)
{
    CHECK(hw::div64(7, 2) == 3);
    CHECK(hw::div64(-7, 2) == -3);
    CHECK(hw::div32(-7, 2) == -3);
    CHECK((-3_fx / 2).raw() == -6144);
}

TEST(fixed_division_is_accurate)
{
    Lcg rng;
    double worst = 0;
    for (int i = 0; i < 10000; i++)
    {
        int a = rng.range(-200000, 200000), b = rng.range(1, 200000); // raw values
        fx12 q = fx12::fromRaw(a) / fx12::fromRaw(b);
        double exact = double(a) / double(b);
        worst = std::max(worst, std::abs(q.raw() / 4096.0 - exact));
    }
    CHECK(worst <= 1.0 / 4096.0); // truncation: off by less than one step
}

TEST(vector_length_matches_sqrt)
{
    Lcg rng;
    int worst = 0;
    for (int i = 0; i < 10000; i++)
    {
        Vector2 v{fx12::fromRaw(rng.range(-4000000, 4000000)), fx12::fromRaw(rng.range(-4000000, 4000000))};
        double x = v.x.raw() / 4096.0, y = v.y.raw() / 4096.0;
        worst = std::max(worst, rawError(v.length(), std::sqrt(x * x + y * y)));
    }
    CHECK(worst <= 1);
}

TEST(length_squared_overflow_panics)
{
    Vector2 big{800, 0}; // 800^2 = 640000 > fx12 max (~524288)
    CHECK_PANICS(big.lengthSquared());
    CHECK(big.length() == 800); // length() works in 64 bits, so it's fine
}

TEST(inverse_undoes_transform)
{
    // Each matrix entry is rounded to 2^-12; that relative error is multiplied
    // by coordinates of up to ~140 px and a scale ratio of up to 4, giving
    // round-trip errors of order 0.07 px (measured worst case: 284 raw).
    // Allow 1/8 px: anything larger would mean a real bug.
    Lcg rng;
    int worst = 0;
    for (int i = 0; i < 2000; i++)
    {
        int angle = rng.range(0, 32767);
        fx12 scale = fx12::fromRaw(rng.range(2048, 8192)); // 0.5x .. 2x
        Transform2D t = Transform2D::fromTRS({rng.range(-200, 200), rng.range(-200, 200)}, angle, {scale, scale});
        Vector2 p{rng.range(-100, 100), rng.range(-100, 100)};
        Vector2 back = t.inverse() * (t * p);
        worst = std::max({worst, std::abs((back.x - p.x).raw()), std::abs((back.y - p.y).raw())});
    }
    CHECK(worst <= 4096 / 8);
}

TEST(singular_inverse_panics)
{
    Transform2D flat = Transform2D::make({0, 0}, 1, 0, {0, 1}); // x scale 0
    CHECK_PANICS(flat.inverse());
}
