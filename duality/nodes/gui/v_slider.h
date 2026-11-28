// VSlider: a Slider along y (the top is maxValue) (slider.h).

#pragma once

#include "duality/nodes/gui/slider.h"

/// A slider along y: minValue at the bottom of its box, maxValue at the top; the d-pad's up and down move it.
class VSlider : public Slider
{
    DL_NODE(VSlider, Slider)

protected:
    bool vertical() const override { return true; }
};
