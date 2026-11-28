// HSlider: a Slider along x (slider.h).

#pragma once

#include "duality/nodes/gui/slider.h"

/// A slider along x: minValue at the left end of its box, maxValue at the right; the d-pad's left and right move it.
class HSlider : public Slider
{
    DL_NODE(HSlider, Slider)

protected:
    bool vertical() const override { return false; }
};
