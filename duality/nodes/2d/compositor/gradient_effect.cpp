#include "duality/nodes/2d/compositor/gradient_effect.h"

#include <algorithm>

DL_TYPE(GradientEffect,
        DL_FIELD(from),
        DL_FIELD(to),
        DL_FIELD(top),
        DL_FIELD(bottom));

void GradientEffect::line(Engine, int y, ScreenLine &l) const
{
    const int span = std::max(1, bottom - top);
    const int t = std::clamp(y - top, 0, span); // 0 at the top .. span at the bottom
    auto mix = [&](int a, int b) { return (a * (span - t) + b * t + span / 2) / span; };
    l.backdrop = Color::rgb(mix(from.red(), to.red()), mix(from.green(), to.green()), mix(from.blue(), to.blue()));
}
