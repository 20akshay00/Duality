// Tests for core/random.h (PCG32).

#include "duality/core/random.h"
#include "tests/check.h"

#include <cmath>

// The reference implementation's demo (pcg32-demo.c, pcg-c-basic) seeds with
// pcg32_srandom_r(&rng, 42, 54) and prints these first six numbers.
TEST(random_matches_the_pcg32_reference_sequence)
{
    Random rng(42, 54);
    const uint32_t expected[] = {0xa15c02b7, 0x7b47f409, 0xba1d3330, 0x83d2f293, 0xbfa4784b, 0xcbed606e};
    for (uint32_t e : expected)
        CHECK(rng.next() == e);
}

// constexpr: the same generator runs in the compiler.
static_assert(Random(42, 54).next() == 0xa15c02b7);

TEST(random_range_stays_in_bounds_and_is_roughly_uniform)
{
    Random rng(7);
    int counts[10] = {};
    const int N = 100000;
    for (int i = 0; i < N; i++)
    {
        int v = rng.range(-3, 7); // 10 values: -3 .. 6
        CHECK(v >= -3 && v < 7);
        counts[v + 3]++;
    }
    // Each bucket expects 10000; the standard deviation is about 95.
    for (int c : counts)
        CHECK(std::abs(c - N / 10) < 600);
}

TEST(random_range_handles_the_extremes)
{
    Random rng(1);
    for (int i = 0; i < 100; i++)
        CHECK(rng.range(5, 6) == 5);
    // The whole int range: hi - lo doesn't fit in an int (computed in 64 bits).
    for (int i = 0; i < 100; i++)
        (void)rng.range(-2147483647 - 1, 2147483647);
    CHECK_PANICS(rng.range(3, 3));
}

TEST(random_fx_and_chance)
{
    Random rng(3);
    for (int i = 0; i < 1000; i++)
    {
        fx12 v = rng.fx(1.0_fx, 2.5_fx);
        CHECK(v >= 1.0_fx && v < 2.5_fx);
    }
    int hits = 0;
    for (int i = 0; i < 40000; i++)
        hits += rng.chance(1, 4);
    CHECK(std::abs(hits - 10000) < 400);
}

TEST(random_same_seed_same_sequence)
{
    Random a(99), b(99), c(100);
    bool differs = false;
    for (int i = 0; i < 50; i++)
    {
        uint32_t x = a.next();
        CHECK(x == b.next());
        differs = differs || x != c.next();
    }
    CHECK(differs);
}
