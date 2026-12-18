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
///
/// A `Slider` is not placed in scenes itself: use `HSlider` for a row or `VSlider` for a column. Use
/// one for a setting the player chooses within limits, such as a volume or a speed; to only show a
/// value, use `TextureProgressBar`.
///
/// Like `Button`, it draws nothing itself. Set `size` to the length of the track, give it a Sprite2D
/// child for the track and one named "Grabber" for the knob; the Grabber is moved along the box to
/// the value. Then connect `valueChanged`:
///
///     { "name": "Volume", "type": "HSlider", "parent": ".",
///       "props": { "position": [128, 300], "size": [96, 16], "maxValue": 31, "value": 20 } },
///     { "name": "Grabber", "type": "Sprite2D", "parent": "Volume", "props": { "texture": "ui/knob" } }
///
/// The stylus sets the value where it touches the box, and dragging keeps setting it, also outside
/// the box, until the stylus lifts. While it has the focus, each d-pad press along the slider moves
/// the value one `step`; the other two directions move the focus on, as for any control. When
/// `editable` is false the player can't change the value, but the slider still takes the focus.
/// `moveSound` plays when the player changes the value.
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
    bool engineUsesDrag() const override { return true; } // a list around it doesn't scroll
    bool engineNavigate(Vector2 direction) override;

private:
    void setFromPoint(Vector2 world);
    void moveByPlayer(fx12 to); // setValue, with moveSound when it changed
};
