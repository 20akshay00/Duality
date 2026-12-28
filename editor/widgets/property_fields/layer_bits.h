// A layer property's number as bits (collision layers, a mesh's layers).

#pragma once

#include <cstdint>

// `value` with bit `bit` (0..31) switched, as the 32-bit signed number a scene file holds: all bits are -1,
// and layer 32 alone is negative (the converter refuses 4294967294).
inline int64_t withLayerSwitched(int64_t value, int bit) { return int32_t(uint32_t(value) ^ (1u << bit)); }
