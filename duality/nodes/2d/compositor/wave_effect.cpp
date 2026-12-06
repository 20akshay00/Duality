#include "duality/nodes/2d/compositor/wave_effect.h"

#include "duality/core/math/scalar/trig.h"

DL_TYPE(WaveEffect,
        DL_FIELD(amplitude),
        DL_FIELD(wavelength),
        DL_FIELD(speed),
        DL_FIELD(vertical),
        DL_FIELD(top),
        DL_FIELD(bottom));

void WaveEffect::beginLines(Engine)
{
    const uint32_t length = uint32_t(wavelength < 2 ? 2 : wavelength);
    step_ = (32768u << 8) / length; // a whole turn over `length` lines
}

void WaveEffect::line(Engine, int y, LayerLine &l) const
{
    if (y < top || y >= bottom || amplitude == 0)
        return;
    const int angle = int((uint32_t(phase_) + ((uint32_t(y) * step_) >> 8)) & 0x7FFFu);
    const int offset256 = (sinFx(angle) * amplitude).raw() >> 4; // fx12 -> 1/256 pixel
    (vertical ? l.placement.refY : l.placement.refX) -= offset256;
}
