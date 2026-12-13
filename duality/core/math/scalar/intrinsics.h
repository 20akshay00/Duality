// The maths operations the DS does in dedicated hardware, with a portable
// version for every other platform (the PC test build, later the PC host).
//
// This is the only file in core/ that knows which platform it's compiled for.
// The DS build defines __NDS__ (via the BlocksDS compiler specs).
//
// Each function also has a constexpr path (plain C++), used when the compiler
// evaluates it at compile time, e.g. inside static_assert.

#pragma once

#include <cstdint>
#include <type_traits>

#if defined(__NDS__)
#include <nds/arm9/math.h> // hardware divider and square root unit
#endif

// DL_HOT on a function's declaration: on the DS, its code goes into ITCM (the ARM9's 32 KB of
// instruction memory beside the CPU, read without waiting, unlike main RAM) as 32-bit ARM code
// (faster than the Thumb the rest is compiled to). For the few loops profiling shows dominate a
// frame (the line tables: 193 lines x 2 screens). long_call: ITCM is out of a Thumb branch's
// reach from main RAM, so callers load the address. Elsewhere it means nothing.
#if defined(__NDS__)
#define DL_HOT __attribute__((section(".itcm"), long_call, target("arm"), noinline))
#else
#define DL_HOT
#endif

// DL_HOT_HELPER on a small function a DL_HOT one calls: always inlined, so it runs inside the hot
// function (in ITCM, as ARM code) instead of as a Thumb call out to main RAM. GCC doesn't inline
// on its own across that boundary: a lambda and a template member called by PathSearch::step stayed
// out of line until marked (nm on the ELF shows where each function went).
#define DL_HOT_HELPER __attribute__((always_inline))

// DL_ARM_FILE at the top of a .cpp file, before its other includes: on the DS, everything after it in
// that file is 32-bit ARM code, not Thumb. Thumb has no 64-bit multiply instruction, so code heavy in
// 64-bit products (the 3D collision casts) runs about 1.5 times slower as Thumb (measured in melonDS).
// Unlike DL_HOT the code stays in main RAM: for whole files too large for ITCM. Elsewhere nothing.
#if defined(__NDS__)
#define DL_ARM_FILE _Pragma("GCC target(\"arm\")")
#else
#define DL_ARM_FILE
#endif

namespace hw {

// floor(sqrt(n)) by the bitwise method.
constexpr uint32_t isqrt64(uint64_t n)
{
    uint64_t root = 0;
    uint64_t bit = uint64_t(1) << 62;
    while (bit > n)
        bit >>= 2;
    while (bit != 0)
    {
        if (n >= root + bit)
        {
            n -= root + bit;
            root = (root >> 1) + bit;
        }
        else
        {
            root >>= 1;
        }
        bit >>= 2;
    }
    return uint32_t(root);
}

// 64-bit / 32-bit signed division, truncating toward zero.
constexpr int32_t div64(int64_t num, int32_t den)
{
#if defined(__NDS__)
    if (!std::is_constant_evaluated())
        return ::div64(num, den); // DS hardware divider
#endif
    return int32_t(num / den);
}

// 32-bit / 32-bit signed division, truncating toward zero.
constexpr int32_t div32(int32_t num, int32_t den)
{
#if defined(__NDS__)
    if (!std::is_constant_evaluated())
        return ::div32(num, den);
#endif
    return num / den;
}

// 64-bit / 64-bit signed division, truncating toward zero (the divider's 64/64 mode). For the rare
// sums too big for div64's 32-bit denominator, such as a 3D matrix inverse.
constexpr int64_t div64by64(int64_t num, int64_t den)
{
#if defined(__NDS__)
    if (!std::is_constant_evaluated())
        return ::div64_64(num, den);
#endif
    return num / den;
}

// floor(sqrt(n)) for a 64-bit n.
constexpr uint32_t sqrt64(uint64_t n)
{
#if defined(__NDS__)
    if (!std::is_constant_evaluated())
        return ::sqrt64(n); // DS hardware square root unit
#endif
    return isqrt64(n);
}

} // namespace hw
