// Button: a Control that is pressed (Godot's Button, without its own drawing: a
// Label child is its text). Walkthrough: docs/transitions.html, section 9.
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
