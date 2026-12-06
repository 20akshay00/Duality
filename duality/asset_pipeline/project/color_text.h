// Colors as the asset pipeline's files write them ("#rrggbb", "#rrggbbaa", "+rrggbb" when
// overbright): scenes, materials, art import settings. PC only.

#pragma once

#include "duality/core/color.h"

#include <string>

// "#rrggbb" (opaque) or "#rrggbbaa" -> a Color, each channel rounded to 5 bits, the
// alpha kept as it is; overbright with "+rrggbb" after it (the part above 1: Color::boost).
// False if malformed.
bool parseColor(const std::string &text, Color &color);
// The other way: "#rrggbb" when opaque, else "#rrggbbaa", then "+rrggbb" if overbright; each
// 5-bit channel spread over 8 bits (31 -> ff).
std::string colorText(Color color);
