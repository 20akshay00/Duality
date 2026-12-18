// The platformer's palette (palette 1): the colours its procedural sprites are drawn in.

#pragma once

#include "duality/core/color.h"

#include <cstdint>

enum Colour : uint8_t { CLEAR, BODY, EYE, FEET, GOLD, GOLD_DARK, SHINE, PLANK, PLANK_DARK, BLADE, BLADE_DARK };

inline constexpr uint16_t PALETTE[] = {rgb15(31, 22, 6), rgb15(4, 4, 8),     rgb15(20, 8, 4),
                                       rgb15(31, 26, 4), rgb15(22, 16, 2),   rgb15(31, 31, 24),
                                       rgb15(20, 13, 6), rgb15(12, 7, 3),    rgb15(28, 6, 6),
                                       rgb15(16, 2, 2)};
