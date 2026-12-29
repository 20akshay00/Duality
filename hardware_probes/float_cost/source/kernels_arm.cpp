// The loops as the engine compiles DL_HOT code: ARM, in ITCM.
#include "duality/core/math/scalar/intrinsics.h"
DL_ARM_FILE
#include "duality/core/math/scalar/fixed.h"

#define PLACE DL_HOT
#define KERNEL_SET armKernels
#include "kernels.inc"
