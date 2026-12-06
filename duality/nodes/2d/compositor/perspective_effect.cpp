#include "duality/nodes/2d/compositor/perspective_effect.h"

#include "duality/core/math/scalar/trig.h"

#include <algorithm>

DL_TYPE(PerspectiveEffect,
        DL_FIELD(horizon),
        DL_FIELD(height),
        DL_FIELD(focal),
        DL_FIELD(drawDistance),
        DL_FIELD(fog));

// Line y, d lines below the horizon, sees the floor at distance D = focal * height / d, where
// one screen pixel is lambda = height / d floor pixels. Looking along f = (sin a, -cos a), with
// the screen's x along r = (cos a, sin a): screen x shows camera + D f + (x - 128) lambda r.
void PerspectiveEffect::beginLines(Engine)
{
    sin_ = sinFx(rotation);
    cos_ = cosFx(rotation);
    height_ = std::clamp(height, 1, 127);
    focal_ = std::clamp(focal, 1, 4096);
    far_ = std::max(16, drawDistance);
    fog_ = std::clamp(fog, 0, 16);
    repeats_ = parentRepeats();
}

void PerspectiveEffect::line(Engine, int y, LayerLine &l) const
{
    ImagePlacement &p = l.placement;
    const int d = y - horizon;
    const fx12 lambda = d > 0 ? std::min(fx12(height_) / d, fx12(127)) : fx12(0);
    const fx12 distance = lambda * focal_;
    const int far = far_;
    if (d <= 0 || (!repeats_ && distance > fx12(far)))
    {
        p = {0, 0, 0, 0, -(1 << 20), -(1 << 20)}; // nowhere in the map: nothing (the map doesn't wrap)
        return;
    }
    const fx12 s = sin_, c = cos_;
    const Vector2 f{s, -c}, r{c, s};
    const Vector2 start = position + f * distance - r * (lambda * 128); // screen x = 0
    p.pa = int16_t(fx8(lambda * c).raw());
    p.pc = int16_t(fx8(lambda * s).raw());
    p.pb = p.pd = 0; // each line is placed whole
    p.refX = fx8(start.x).raw();
    p.refY = fx8(start.y).raw();
    if (fog_ > 0) // thicker with distance, up to `fog` at drawDistance
    {
        const int depth = std::min(far, distance.toInt());
        l.opacity = std::min(l.opacity, 16 - fog_ * depth / far);
    }
}
