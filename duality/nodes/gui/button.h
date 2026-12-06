// Button: a Control that is pressed (Godot's Button, without its own drawing: a
// Label child is its text). Walkthrough: docs/learning/transitions.html, section 9.
//
//     { "name": "Play", "type": "Button", "parent": ".",
//       "props": { "position": [128, 320], "size": [96, 18], "autofocus": true,
//                  "pressSound": "ui/click" } },
//     "connections": [ { "from": "Play", "signal": "pressed", "to": ".", "method": "onPlay" } ]
//
// Pressed by ui_accept while it has the focus, or by lifting the stylus inside
// its box after tapping it (sliding out first cancels, as on phones).
//
//   disabled     not pressed (it can still take the focus, as in Godot)
//   focusSound   an effect played when the d-pad moves the focus onto it
//   pressSound   an effect played when it is pressed
//   pressed      the signal

#pragma once

#include "duality/nodes/gui/control.h"
#include "duality/nodes/object/signal.h"

struct SoundEntry;

/// A control that is pressed: by A (ui_accept) while it has the focus, or by lifting the stylus inside
/// it after tapping it. A Label child is its text.
///
/// Use it for menu entries and on-screen commands. It draws nothing itself: a Label child gives its
/// text and a Sprite2D child its background, and a child named "Focus" shows while it has the focus.
/// For a button drawn from one image whose frames show its states, use `TextureButton`.
///
/// Set `size` to the area that takes taps; `focusMode` is All, so both the stylus and the d-pad
/// reach it. Sliding the stylus out of the box before lifting it cancels the press. Connect `pressed`
/// in the scene or in code, and call `press()` to press it as the player would, with its sound:
///
///     play->pressed.connect<&Title::onPlay>(this);
///     if (input::pressed("ui_cancel"))
///         back->press(); // B works as Back
///
/// A `disabled` button can still take the focus but is not pressed. `focusSound` plays when the
/// d-pad moves the focus onto it and `pressSound` when it is pressed. `pressed` is emitted at the
/// start of the frame, before `process()`, in the frame of the input.
class Button : public Control
{
    DL_NODE(Button, Control)

public:
    Button() { focusMode = FocusMode::All; }

    /// Not pressed (it can still take the focus).
    bool disabled = false;
    /// An effect played when the d-pad moves the focus onto it, by name (sounds/).
    const SoundEntry *focusSound = nullptr;
    /// An effect played when it is pressed, by name (sounds/).
    const SoundEntry *pressSound = nullptr;
    /// Emitted when it is pressed (not while disabled).
    Signal<> pressed;

    /// Presses it from code, as the player would: plays pressSound and emits `pressed`, unless disabled.
    void press();

protected:
    void engineFocusChanged(bool focused, bool byNavigation) override;
    void engineTouchReleased(Vector2 at, bool inside) override;
    void engineAccept() override { press(); }
};
