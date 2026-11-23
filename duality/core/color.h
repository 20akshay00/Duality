// Colours as the DS stores them: 15 bits, 5 per channel (0..31), as
// 0bbbbbgggggrrrrr.

#pragma once

#include <cstdint>

constexpr uint16_t rgb15(int r, int g, int b)
{
    return uint16_t((r & 31) | ((g & 31) << 5) | ((b & 31) << 10));
}

static_assert(rgb15(31, 0, 0) == 0x001F && rgb15(0, 0, 31) == 0x7C00);
