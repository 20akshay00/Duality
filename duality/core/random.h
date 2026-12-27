// Random numbers: PCG32 (Melissa O'Neill, 2014, https://www.pcg-random.org).
//
//   Random rng{seed};
//   uint32_t r = rng.next();               // uniform over all 32-bit values
//   int x      = rng.range(16, 240);       // uniform in [16, 240)
//   fx12 v     = rng.fx(1.0_fx, 2.5_fx);   // uniform in [1.0, 2.5)
//   bool b     = rng.chance(1, 4);         // true with probability 1/4
//
// How PCG32 works: the state is a 64-bit linear congruential generator
// (state = state * A + inc), which alone has weak low bits. The output
// function fixes that: it xor-shifts the high bits together and rotates the
// result by an amount taken from the top 5 bits of the state. Period 2^64.
//
// Integer-only, so the DS and the PC produce the same sequence for the same
// seed (tests check exact values; replays become possible). The 64-bit
// multiply costs a few ARM9 instructions (umull/mla).
//
// range() uses Lemire's method (2019): multiply a 32-bit random number by the
// range size and keep the high 32 bits, rejecting the few values that would
// make some results more likely than others. `next() % n` would be biased.

#pragma once

#include "duality/core/assert.h"
#include "duality/core/math/scalar/fixed.h"

#include <cstdint>

class Random
{
public:
    // `stream` selects one of 2^63 independent sequences (any value works).
    explicit constexpr Random(uint64_t seed = 0x853c49e6748fea9bULL, uint64_t stream = 0xda3e39cb94b95bdbULL)
    {
        reseed(seed, stream);
    }

    // The reference implementation's seeding (pcg32_srandom_r).
    constexpr void reseed(uint64_t seed, uint64_t stream = 0xda3e39cb94b95bdbULL)
    {
        state_ = 0;
        inc_ = (stream << 1) | 1u; // must be odd
        next();
        state_ += seed;
        next();
    }

    constexpr uint32_t next()
    {
        uint64_t old = state_;
        state_ = old * 6364136223846793005ULL + inc_; // unsigned: wraps by definition
        uint32_t xorshifted = uint32_t(((old >> 18u) ^ old) >> 27u);
        uint32_t rot = uint32_t(old >> 59u);
        // Rotate right by rot. (32 - rot) & 31 keeps the shift below 32 when rot is 0:
        // shifting a 32-bit value by 32 is undefined behaviour.
        return (xorshifted >> rot) | (xorshifted << ((32u - rot) & 31u));
    }

    // Uniform in [lo, hi). hi must be greater than lo.
    constexpr int range(int lo, int hi)
    {
        DL_ASSERT(hi > lo, "Random::range(%d, %d): empty range", lo, hi);
        // Added as unsigned: lo + an offset past INT_MAX would overflow as int, though the sum fits.
        return int(uint32_t(lo) + below(uint32_t(int64_t(hi) - lo)));
    }

    // Uniform in [lo, hi), at fx12 resolution (1/4096).
    constexpr fx12 fx(fx12 lo, fx12 hi) { return fx12::fromRaw(range(lo.raw(), hi.raw())); }

    // True with probability numerator / denominator.
    constexpr bool chance(int numerator, int denominator) { return range(0, denominator) < numerator; }

    // The game's generator, which weighted tables draw from (tables::areas::meadow.encounters.pick()).
    // The engine seeds it from the clock as the game starts, so each play differs, except in a replay
    // (PC --input, DS `build REPLAY=`), where it keeps a fixed seed, so a replay draws the same each run.
    // A game that wants its own sequence (a seeded dungeon) keeps a Random of its own and passes it.
    static Random &game();

    // Where the generator is in its sequence. Lockstep's state checksum (nodes/lockstep) hashes it:
    // two consoles that drew a different number of times then differ, even before any result shows.
    constexpr uint64_t state() const { return state_; }

private:
    // Uniform in [0, n), n > 0 (Lemire's nearly divisionless method).
    constexpr uint32_t below(uint32_t n)
    {
        uint64_t m = uint64_t(next()) * n;
        uint32_t low = uint32_t(m);
        if (low < n) // rarely true: only then can the result be biased
        {
            uint32_t threshold = (0u - n) % n; // 2^32 mod n
            while (low < threshold)
            {
                m = uint64_t(next()) * n;
                low = uint32_t(m);
            }
        }
        return uint32_t(m >> 32);
    }

    uint64_t state_ = 0;
    uint64_t inc_ = 0;
};
