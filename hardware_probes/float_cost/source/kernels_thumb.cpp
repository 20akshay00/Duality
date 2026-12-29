// The loops as the engine compiles ordinary code: Thumb, in main RAM.
#include "duality/core/math/scalar/fixed.h"

#define PLACE __attribute__((noinline))
#define KERNEL_SET thumbKernels
#include "kernels.inc"
