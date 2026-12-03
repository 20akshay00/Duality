// VSlider: a Slider along y (the top is maxValue) (slider.h).

#pragma once

#include "duality/nodes/gui/slider.h"

/// A slider along y: minValue at the bottom of its box, maxValue at the top; the d-pad's up and down move it.
///
/// Everything else is `Slider`'s: the stylus sets the value where it touches, and the "Grabber"
/// child moves along y only, so its x stays where the scene put it. The d-pad's left and right move
/// the focus to the next control, which suits a row of sliders such as a sound mixer. The box's
/// height is the track's length; its width is only the width of the area that takes taps.
class VSlider : public Slider
{
    DL_NODE(VSlider, Slider)

protected:
    bool vertical() const override { return true; }
};
