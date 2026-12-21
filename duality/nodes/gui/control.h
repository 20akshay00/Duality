// Control: the base of the GUI nodes (Godot's Control, much reduced). It draws
// nothing itself: its children (Labels, Sprite2Ds) are its look. What it adds is
// a box that takes focus and touches. Walkthrough: docs/learning/transitions.html, section 9.
//
//     { "name": "Play", "type": "Button", "parent": "Menu",
//       "props": { "position": [128, 320], "size": [96, 18], "autofocus": true } },
//     { "name": "Focus", "type": "Sprite2D", "parent": "Play", ... }   // shown while focused
//
//   size        the box, centred on the node's global position (like an Area2D's rect),
//               in world pixels (Node2D scale and rotation are ignored).
//   focusMode   None: never focused; Touch: by a tap only; All: by a tap and by the
//               d-pad. Button's default is All, Control's None.
//   autofocus   take the focus on entering the tree (if nothing else has it).
//
// One control in the tree has the focus (or none). The GUI pass (nodes/servers/gui_input.h)
// runs at the start of each frame, before process():
//   - a tap: the topmost control under the stylus (the last one in tree order, as
//     it is drawn last) gets `touched`, and the focus if its focusMode allows;
//     lifting the stylus tells that control whether the stylus was still inside
//     (a Button is pressed then);
//   - ui_up / ui_down / ui_left / ui_right move the focus to the control named by
//     focusNeighbourUp (and so on) if set, else the nearest control with focusMode All
//     in that direction (by box centres; see gui_input.h);
//   - ui_accept is passed to the focused control (a Button is pressed);
//   - each frame a stylus gesture happens (input::gestures()), the control the touch began on
//     gets guiInput, also while a drag is outside its box; on a release, before it is told.
// A child named "Focus" is shown only while its control has the focus.
// Hidden controls (not visible in the tree) take no touches or focus, and lose
// the focus when hidden. Leaving the tree drops the focus without focusExited.
// Input is muted during a transition's "out", so the GUI is too.
//
// Focus scopes (F11): a control with focusScope opens when shown and closes when hidden or
// freed; the GUI pass keeps the open ones on a stack (gui_input.h). Propagate only notices the
// change; the opening and closing, with their focus signals, wait for the GUI pass, since
// propagate is no place for game code to run.
//
// Inside a ScrollContainer, an item (a child control of its content) whose box doesn't fit in the
// container's box is not drawn and takes no touches, but stays visible to the d-pad
// (isVisibleBeforeClipping): focusing it scrolls it into view.

#pragma once

#include "duality/core/input/gestures.h"
#include "duality/core/math/linalg/vector2.h"
#include "duality/nodes/2d/canvas/node2d.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/nodes/object/signal.h"

#include <cstdint>

/// How a control can take the focus.
enum class FocusMode : uint8_t
{
    /// Never.
    None,
    /// By a tap only.
    Touch,
    /// By a tap and by the d-pad.
    All,
};

DL_ENUM(FocusMode,
        DL_ENUM_VALUE(FocusMode, None),
        DL_ENUM_VALUE(FocusMode, Touch),
        DL_ENUM_VALUE(FocusMode, All))

/// The base of GUI nodes: a box that takes the focus and touches. It draws nothing; its children (a
/// Label, a Sprite2D) are its look.
///
/// Use a plain `Control` for a box that only needs to be tapped or focused; for menus, pick one of its
/// kinds: `Button` to be pressed, `HSlider` or `VSlider` to set a value, `Keyboard` to type text, and
/// `HBoxContainer` or `VBoxContainer` to line them up. The DS has two inputs for a menu: the stylus on
/// the touch screen (the bottom one) and the d-pad with the face buttons. A control serves both.
///
/// `size` is the box, centred on the node's position. One control in the tree has the focus, or none:
/// a tap gives it to the topmost control under the stylus (the last in tree order) and emits
/// `touched`; `ui_up`, `ui_down`, `ui_left` and `ui_right` move it to the nearest control in that
/// direction; `grabFocus()` takes it from code. `focusMode` says which of these may focus it, and
/// `autofocus` takes the focus on entering the tree. A child named "Focus" is shown only while the
/// control has the focus, so a highlight or an arrow needs no code:
///
///     play->grabFocus();
///     play->focusEntered.connect<&Title::onPlayFocused>(this);
///
/// Touches come from the bottom screen only: a control on the top screen can take the focus by the
/// d-pad but can't be tapped. Put controls under a CanvasLayer on a screen with a camera: touches are
/// in screen pixels. Hidden controls take no touches or focus, and the GUI takes no input during a
/// transition's "out", so a menu can't start two scene changes.
class Control : public Node2D
{
    DL_NODE(Control, Node2D)

public:
    /// The box's width and height in pixels, centred on the node (scale and rotation are ignored).
    Vector2 size;
    /// How it can take the focus: None, Touch (a tap) or All (a tap or the d-pad).
    FocusMode focusMode = FocusMode::None;
    /// Take the focus on entering the tree, if no other control has it.
    bool autofocus = false;
    /// The control `ui_left` moves the focus to, instead of the nearest one to the left. It needs a
    /// focusMode of All and must be visible, else the nearest one is taken.
    /// @group Focus neighbours
    NodeRef<Control> focusNeighbourLeft;
    /// The control `ui_up` moves the focus to, instead of the nearest one above. It needs a focusMode of
    /// All and must be visible, else the nearest one is taken.
    /// @group Focus neighbours
    NodeRef<Control> focusNeighbourUp;
    /// The control `ui_right` moves the focus to, instead of the nearest one to the right. It needs a
    /// focusMode of All and must be visible, else the nearest one is taken.
    /// @group Focus neighbours
    NodeRef<Control> focusNeighbourRight;
    /// The control `ui_down` moves the focus to, instead of the nearest one below. It needs a focusMode
    /// of All and must be visible, else the nearest one is taken. Use the four to wrap a menu around
    /// (the last entry's down neighbour is the first) or to jump between columns.
    /// @group Focus neighbours
    NodeRef<Control> focusNeighbourDown;
    /// Holds the focus while shown, for a menu opened over another (a submenu, a command window over a
    /// party window). Showing it opens it: the control that had the focus is remembered and the focus
    /// moves to the first control inside that can take it (one with autofocus first). While it is the
    /// last one opened, the d-pad and taps reach only controls inside it. Hiding it, or freeing it,
    /// closes it and gives the focus back to the control that opened it. At most 8 open at once.
    /// @group Focus scope
    bool focusScope = false;
    /// `ui_cancel` hides it, which closes it. Turn it off to decide in code, on `cancelled` (say, to
    /// ask "Quit without saving?" first, or to leave a pushed state).
    /// @group Focus scope
    /// @showIf focusScope true
    bool closeOnCancel = true;

    /// It took (focusEntered) or lost (focusExited) the focus.
    Signal<> focusEntered, focusExited;
    /// The stylus came down on it (the topmost control there).
    Signal<> touched; // the stylus came down on this control (the topmost one there)
    /// The stylus did something on it: a tap, double tap, long press, drag or flick (see
    /// input::Gestures, in bottom-screen pixels). Emitted on every frame something happens, to the
    /// control the stylus first came down on, also while a drag leaves its box.
    Signal<const input::Gestures &> guiInput;
    /// The player backed out with `ui_cancel`: on a focus scope, while it was the last one opened
    /// (before closeOnCancel hides it); on a Keyboard, B with no text.
    Signal<> cancelled;

    /// Takes the focus from whichever control has it.
    ///
    /// Ignored outside the tree or with focusMode None. Taps and the d-pad do the same.
    void grabFocus();
    /// Gives up the focus if this control has it: then no control has it.
    void releaseFocus();
    /// Whether this control has the focus.
    bool hasFocus() const;

    // The box in world space, as of the last propagate().
    bool hasPoint(Vector2 world) const;
    Vector2 centre() const { return globalPosition(); }

    // The hand-set neighbour for a d-pad direction (a unit step), or nullptr.
    Control *focusNeighbour(Vector2 direction) const;

    InheritedState propagate(InheritedState fromParent) override;

protected:
    void engineEnterTree() override;
    void engineExitTree() override;

    // For GUI node types (Button), called by the GUI pass:
    virtual void engineFocusChanged(bool /*focused*/, bool /*byNavigation*/) {} // byNavigation: the d-pad moved it
    virtual void engineTouchPressed(Vector2 /*at*/) {}                // the stylus came down on it (world point)
    virtual void engineTouchReleased(Vector2 /*at*/, bool /*inside*/) {} // and lifted (inside: still in its box)
    virtual void engineTouchHeld(Vector2 /*at*/) {} // each later frame the stylus stays down (anywhere)
    virtual void engineAccept() {}                                  // ui_accept while focused
    // A d-pad direction while focused; true if the control used it (a Keyboard moves
    // between its keys), false to let the GUI move the focus to the next control.
    virtual bool engineNavigate(Vector2 /*direction*/) { return false; }
    // Every frame a stylus gesture happens, to the control the touch began on (with guiInput).
    virtual void engineGesture(const input::Gestures & /*gestures*/) {}
    // A control under it took the focus (a ScrollContainer scrolls it into view).
    virtual void engineDescendantFocused(Control & /*focused*/, bool /*byNavigation*/) {}
    // A drag began on a control under it that doesn't use drags itself: take it over? (A
    // ScrollContainer does, along its axis; the control under it is released outside.)
    virtual bool engineTakesDrag(const input::Gestures & /*gestures*/) const { return false; }
    // Whether this control uses a drag itself (a slider), so no container above takes it over.
    virtual bool engineUsesDrag() const { return false; }
    // Whether this control uses ui_cancel itself while focused (a Keyboard deletes with it), so the
    // focus scope around it doesn't close.
    virtual bool engineUsesCancel() const { return false; }

private:
    friend class GuiInput;
    void setFocused(bool focused, bool byNavigation); // shows the "Focus" child, emits the signal
    // A focus scope: whether it was shown at the last propagate() (or closed by ui_cancel since).
    // A change is handed to the GUI pass, which opens or closes the scope at its next update.
    bool scopeShown_ = false;
};
