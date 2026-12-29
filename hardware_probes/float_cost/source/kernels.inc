// Included by kernels_thumb.cpp and kernels_arm.cpp, which define PLACE and KERNEL_SET.
// The empty asm statements hide the values from the compiler, so that it can neither compute an
// operation early nor drop it, and every loop has the same loads and stores as `empty`.

#include "kernels.h"

#include <bit>

namespace {

fx12 toFx(int32_t word) { return fx12::fromRaw(word); }
float toFloat(int32_t word) { return std::bit_cast<float>(word); }
int32_t toWord(fx12 v) { return v.raw(); }
int32_t toWord(float v) { return std::bit_cast<int32_t>(v); }
int32_t toWord(bool v) { return v; }

#define OPERATION(NAME, RESULT)                                              \
    PLACE void NAME(const int32_t *a, const int32_t *b, int32_t *out)        \
    {                                                                        \
        for (int i = 0; i < COUNT; i++)                                      \
        {                                                                    \
            int32_t x = a[i], y = b[i];                                      \
            asm volatile("" : "+r"(x), "+r"(y));                             \
            out[i] = RESULT;                                                 \
        }                                                                    \
    }

OPERATION(empty, x)
OPERATION(fxAdd, toWord(toFx(x) + toFx(y)))
OPERATION(fxMul, toWord(toFx(x) * toFx(y)))
OPERATION(fxDiv, toWord(toFx(x) / toFx(y)))
OPERATION(fxLess, toWord(toFx(x) < toFx(y)))
OPERATION(floatAdd, toWord(toFloat(x) + toFloat(y)))
OPERATION(floatMul, toWord(toFloat(x) * toFloat(y)))
OPERATION(floatDiv, toWord(toFloat(x) / toFloat(y)))
OPERATION(floatLess, toWord(toFloat(x) < toFloat(y)))

// A point through a 3x4 matrix: 9 multiplications and 9 additions. `a` holds the points, `m` the matrix.
PLACE void fxTransform(const int32_t *a, const int32_t *m, int32_t *out)
{
    for (int i = 0; i < VECTORS; i++, a += 3)
        for (int row = 0; row < 3; row++)
        {
            const int32_t *r = m + row * 4;
            const int64_t sum = int64_t(r[0]) * a[0] + int64_t(r[1]) * a[1] + int64_t(r[2]) * a[2];
            *out++ = toWord(fx12::fromProductSum(sum) + toFx(r[3]));
        }
}

PLACE void floatTransform(const int32_t *a, const int32_t *m, int32_t *out)
{
    for (int i = 0; i < VECTORS; i++, a += 3)
        for (int row = 0; row < 3; row++)
        {
            const int32_t *r = m + row * 4;
            *out++ = toWord(toFloat(r[0]) * toFloat(a[0]) + toFloat(r[1]) * toFloat(a[1]) +
                            toFloat(r[2]) * toFloat(a[2]) + toFloat(r[3]));
        }
}

} // namespace

constinit const KernelSet KERNEL_SET = {empty,    fxAdd,    fxMul,    fxDiv,     fxLess,        fxTransform,
                              floatAdd, floatMul, floatDiv, floatLess, floatTransform};
