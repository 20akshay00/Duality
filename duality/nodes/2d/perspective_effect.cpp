#include "duality/nodes/2d/perspective_effect.h"

#include "duality/core/math/trig.h"

#include <algorithm>

DL_TYPE(PerspectiveEffect,
        DL_FIELD(horizon),
        DL_FIELD(height),
        DL_FIELD(focal),
        DL_FIELD(drawDistance),
        DL_FIELD(repeat),
        DL_FIELD(fog));

// Line y, d lines below the horizon, sees the floor at distance D = focal * height / d, where
// one screen pixel is lambda = height / d floor pixels. Looking along f = (sin a, -cos a), with
// the screen's x along r = (cos a, sin a): screen x shows camera + D f + (x - 128) lambda r.
void PerspectiveEffect::line(Engine, int y, LayerLine &l) const
{
    ImagePlacement &p = l.placement;
    const int d = y - horizon;
    const fx12 lambda = d > 0 ? std::min(fx12(std::clamp(height, 1, 127)) / d, fx12(127)) : fx12(0);
    const fx12 distance = lambda * std::clamp(focal, 1, 4096);
    const int far = std::max(16, drawDistance);
    if (d <= 0 || (!repeat && distance > fx12(far)))
    {
        p = {0, 0, 0, 0, -(1 << 20), -(1 << 20)}; // nowhere in the map: nothing (the map doesn't wrap)
        return;
    }
    const fx12 s = sinFx(rotation), c = cosFx(rotation);
    const Vector2 f{s, -c}, r{c, s};
    const Vector2 start = position + f * distance - r * (lambda * 128); // screen x = 0
    p.pa = int16_t(fx8(lambda * c).raw());
    p.pc = int16_t(fx8(lambda * s).raw());
    p.pb = p.pd = 0; // each line is placed whole
    p.refX = fx8(start.x).raw();
    p.refY = fx8(start.y).raw();
    if (fog > 0) // thicker with distance, up to `fog` at drawDistance
    {
        const int depth = std::min(far, distance.toInt());
        l.opacity = std::min(l.opacity, 16 - std::clamp(fog, 0, 16) * depth / far);
    }
}
