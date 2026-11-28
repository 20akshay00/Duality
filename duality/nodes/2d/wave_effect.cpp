#include "duality/nodes/2d/wave_effect.h"

#include "duality/core/math/trig.h"

DL_TYPE(WaveEffect,
        DL_FIELD(amplitude),
        DL_FIELD(wavelength),
        DL_FIELD(speed),
        DL_FIELD(vertical),
        DL_FIELD(top),
        DL_FIELD(bottom));

void WaveEffect::line(Engine, int y, LayerLine &l) const
{
    if (y < top || y >= bottom || amplitude == 0)
        return;
    const int length = wavelength < 2 ? 2 : wavelength;
    const int angle = int((uint32_t(phase_) + uint32_t(y) * 32768u / uint32_t(length)) & 0x7FFFu);
    const int offset256 = (sinFx(angle) * amplitude).raw() >> 4; // fx12 -> 1/256 pixel
    (vertical ? l.placement.refY : l.placement.refX) -= offset256;
}
