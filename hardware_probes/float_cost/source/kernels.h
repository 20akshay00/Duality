// The measured loops, compiled twice from kernels.inc: as the engine's default code (Thumb, main RAM)
// and as its DL_HOT code (ARM, ITCM).
#pragma once

#include <cstdint>

constexpr int COUNT = 240;                  // operations per run of a loop
constexpr int VECTORS = COUNT / 3;          // transforms per run

// Two operands and a result per operation. Raw 32-bit words, so both number types share the loop.
using Kernel = void (*)(const int32_t *a, const int32_t *b, int32_t *out);

struct KernelSet
{
    Kernel empty; // the loop alone: loads and stores, no operation
    Kernel fxAdd, fxMul, fxDiv, fxLess, fxTransform;
    Kernel floatAdd, floatMul, floatDiv, floatLess, floatTransform;
};

extern const KernelSet thumbKernels;
extern const KernelSet armKernels;
