// Range: a control with a value between two limits (Godot's Range), the base of HSlider and
// VSlider (and later a progress bar). Abstract: only its kinds are placed in scenes.
//
//   minValue, maxValue   the limits (fixed point, like all gameplay values)
//   step                 the value is minValue plus a multiple of it (0: any value)
//   value                kept between the limits, on a step; set from a scene before the
//                        limits, it is checked when the node enters the tree
//   valueChanged         emitted with the new value whenever it changes in the tree

#pragma once

#include "duality/nodes/gui/control.h"
#include "duality/nodes/object/signal.h"

/// A control with a value between minValue and maxValue, in steps: the base of HSlider and VSlider.
///
/// A `Range` is not placed in scenes itself: its kinds are. `HSlider` and `VSlider` let the player set
/// the value; `TextureProgressBar` only shows it. What they share is described here.
///
/// The value is kept between `minValue` and `maxValue` and on a `step` from `minValue` (a step of 0
/// allows any value). All are fixed point, like the engine's other gameplay values. `setValue()`
/// fits what it is given to the limits and the step; `ratio()` and `setRatio()` work in 0 to 1
/// instead. A scene may set the value before the limits: it is checked when the node enters the
/// tree.
///
/// `valueChanged` is emitted with the new value whenever it changes in the tree, by the player or by
/// code:
///
///     volume->valueChanged.connect<&Options::onVolume>(this); // void onVolume(fx12 value)
///     health->setValue(health->value() - 10);
///
/// The step also sets how far one d-pad press moves a slider; with a step of 0, a press moves a
/// sixteenth of the range. Choose a step that gives the d-pad player a sensible number of presses
/// from end to end.
class Range : public Control
{
    DL_NODE(Range, Control)

public:
    /// The smallest value.
    /// @group Range
    fx12 minValue = 0;
    /// The largest value.
    /// @group Range
    fx12 maxValue = 100;
    /// The value moves in steps of this from minValue (0: any value). The d-pad moves it one step.
    /// @group Range
    fx12 step = 1;

    /// The value, between minValue and maxValue, on a step.
    /// @group Range
    fx12 value() const { return value_; }
    void setValue(fx12 value);
    /// Where the value is between the limits: 0 at minValue, 1 at maxValue.
    fx12 ratio() const;
    /// Sets the value by where it is between the limits: 0 minValue, 1 maxValue (then fitted to a step).
    void setRatio(fx12 ratio);

    /// Emitted with the new value when it changes (by the player or by code).
    Signal<fx12> valueChanged;

protected:
    Range() = default; // abstract: a Range itself has nothing to show
    void engineEnterTree() override;
    // The value changed (also on entering the tree): a kind moves its look.
    virtual void engineValueShown() {}
    // One step up (+1) or down (-1); a step of 0 moves a sixteenth of the range.
    void moveSteps(int steps);

private:
    fx12 fitted(fx12 value) const; // between the limits, on a step
    fx12 value_ = 0;
};
