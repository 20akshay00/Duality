// Slider: a Range the player moves (Godot's Slider), the base of HSlider and VSlider.
// Abstract. Like Button it draws nothing itself: its children are its look, and a child
// named "Grabber" is moved along its box to show the value.
//
//     { "name": "Volume", "type": "HSlider", "parent": ".",
//       "props": { "position": [128, 300], "size": [96, 16], "maxValue": 31, "value": 20 } },
//     { "name": "Track", "type": "Sprite2D", "parent": "Volume", "props": { "texture": "ui/track" } },
//     { "name": "Grabber", "type": "Sprite2D", "parent": "Volume", "props": { "texture": "ui/knob" } },
//     "connections": [ { "from": "Volume", "signal": "valueChanged", "to": ".", "method": "onVolume" } ]
//
// The stylus: touching the box sets the value at that point, and dragging keeps setting it
// (also outside the box, until the stylus lifts). The d-pad, while it has the focus: one
// step per press along the slider; the other direction moves the focus on.

#pragma once

#include "duality/nodes/gui/range.h"

struct SoundEntry;

/// A range the player sets with the stylus or the d-pad: the base of HSlider and VSlider. A child named
/// "Grabber" is moved along its box to the value.
class Slider : public Range
{
    DL_NODE(Slider, Range)

public:
    /// The player can change the value (the slider can still take the focus when it can't).
    /// @group Slider
    bool editable = true;
    /// An effect played when the player moves the value, by name (sounds/).
    /// @group Slider
    const SoundEntry *moveSound = nullptr;

protected:
    Slider() { focusMode = FocusMode::All; }
    virtual bool vertical() const = 0; // HSlider: along x; VSlider: along y, the top the largest

    void engineValueShown() override;
    void engineTouchPressed(Vector2 at) override { setFromPoint(at); }
    void engineTouchHeld(Vector2 at) override { setFromPoint(at); }
    bool engineNavigate(Vector2 direction) override;

private:
    void setFromPoint(Vector2 world);
    void moveByPlayer(fx12 to); // setValue, with moveSound when it changed
};
