// HSlider: a Slider along x (slider.h).

#pragma once

#include "duality/nodes/gui/slider.h"

/// A slider along x: minValue at the left end of its box, maxValue at the right; the d-pad's left and right move it.
///
/// Everything else is `Slider`'s: the stylus sets the value where it touches, and the "Grabber"
/// child moves along x only, so its y stays where the scene put it. The d-pad's up and down move the
/// focus to the next control, which suits a column of sliders in an options menu. The box's width is
/// the track's length; its height is only the height of the area that takes taps.
class HSlider : public Slider
{
    DL_NODE(HSlider, Slider)

protected:
    bool vertical() const override { return false; }
};
