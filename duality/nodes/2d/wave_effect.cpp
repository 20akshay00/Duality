#include "duality/nodes/2d/wave_effect.h"

#include "duality/core/math/trig.h"

DL_TYPE(WaveEffect,
        DL_FIELD(front),
        DL_FIELD(back),
        DL_FIELD(labels),
        DL_FIELD(amplitude),
        DL_FIELD(wavelength),
        DL_FIELD(speed),
        DL_FIELD(vertical),
        DL_FIELD(top),
        DL_FIELD(bottom));

void WaveEffect::line(Engine, int y, LineState &state) const
{
    if (y < top || y >= bottom || amplitude == 0)
        return;
    const int length = wavelength < 2 ? 2 : wavelength;
    const int angle = int((uint32_t(phase_) + uint32_t(y) * 32768u / uint32_t(length)) & 0x7FFFu);
    const int offset256 = (sinFx(angle) * amplitude).raw() >> 4; // fx12 -> 1/256 pixel
    for (int layer = 0; layer < IMAGE_LAYERS; layer++)
        if (layer == 0 ? front : back)
            (vertical ? state.images[layer].refY : state.images[layer].refX) -= offset256;
    if (labels)
        (vertical ? state.labelScrollY : state.labelScrollX) -= uint16_t(offset256 >> 8);
}
