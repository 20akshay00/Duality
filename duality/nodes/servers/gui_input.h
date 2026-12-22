// GuiInput: the GUI pass over the tree's Controls (nodes/gui/control.h), run by
// the app loop once per frame after input::update() and before process(), so a
// Button's `pressed` reaches the game in the same frame as the input.
// Walkthrough: docs/learning/transitions.html, section 9.
//
// It keeps no list of controls: a tap or a d-pad press (a few per second at most)
// walks the tree in order, which also gives "topmost" for free (the last control
// in tree order is drawn last).
//
// Focus by the d-pad, from the focused control's box centre F to each candidate's
// C (focusMode All, visible, not F itself): along the pressed direction the
// distance `ahead` must be positive; the candidate with the least
// ahead + 2 * |sideways| wins, the first in tree order on a tie. A straight
// line beats a diagonal, and a near diagonal beats a far straight line. A hand-set
// neighbour (Control::focusNeighbourDown...) comes first. Controls scrolled out of a
// ScrollContainer's box count; touches reach only what is drawn.
//
// A drag that starts on a control is handed to the nearest container above that takes it
// (a ScrollContainer, along its axis) unless the control uses drags itself (a slider): the
// control is released outside its box, and the container gets the gestures from then on.
//
// Focus scopes (F11, site/internals/gui-and-input.md, "Focus scopes"): the open ones (Control::focusScope, shown) are
// a stack, the last opened on top. The top one bounds the d-pad search, hand-set neighbours and taps
// to the controls inside it; ui_cancel goes to it. Each entry remembers its opener, the control
// focused when it opened, and gives the focus back to it on closing. Propagate reports shows and
// hides; update() applies them first thing, closes before opens (a menu swapped for another in
// one frame then opens from the first one's opener), closes deepest first.

#pragma once

#include "duality/core/math/linalg/vector2.h"
#include "duality/platform/display_state.h"

#include <optional>

class Control;
class Node;
namespace input {
struct Gestures;
}
struct ScreenLayout;

class GuiInput
{
public:
    // `touched`: the engine whose half of `layout` the stylus touches (the one driving the
    // bottom screen: the sub engine unless the stage swapped them); none: this tree doesn't
    // get the stylus.
    void update(Node *root, const ScreenLayout &layout, std::optional<Engine> touched = Engine::Sub);

    // Two trees' GUI passes with one focus between them: focusing a control in one
    // unfocuses the other's (SceneStage).
    void pairWith(GuiInput &other)
    {
        peer_ = &other;
        other.peer_ = this;
    }

    Control *focus() const { return focus_; }
    // The open focus scopes, oldest first.
    int openScopeCount() const { return scopeCount_; }
    Control *scopeAt(int i) const { return scopes_[i].scope; }

    // Move the focus (nullptr: no focus), with focusExited / focusEntered.
    void setFocus(Control *control, bool byNavigation = false);

    // The nearest control in a direction (unit steps: {0, -1} is up), as the d-pad
    // finds it; nullptr if there is none.
    static Control *neighbour(Node &root, const Control &from, Vector2 direction);
    // The topmost visible control containing a world point; nullptr if none.
    static Control *controlAt(Node &root, Vector2 world);

private:
    friend class Control;
    void autofocus(Control &control); // focused at the next update, if nothing has the focus then
    void remove(Control &control);    // leaving the tree: forgotten, without signals
    static Control *dragTaker(Control &on, const input::Gestures &gestures);

    void scopeShownChanged(Control &scope, bool shown); // from Control::propagate
    void applyScopeChanges();
    void openScope(Control &scope);
    void closeScope(Control &scope);
    Control *topScope() const { return scopeCount_ ? scopes_[scopeCount_ - 1].scope : nullptr; }
    // Whether `c` may take the focus by the d-pad or a tap now: inside the top scope, if any.
    bool insideTopScope(const Control &c) const;

    static constexpr int MAX_SCOPES = 8;
    struct OpenScope
    {
        Control *scope;
        Control *opener; // nullptr: nothing had the focus, or the opener left the tree
    };
    struct ScopeChange
    {
        Control *scope;
        bool shown;
    };
    OpenScope scopes_[MAX_SCOPES];
    int scopeCount_ = 0;
    ScopeChange changes_[MAX_SCOPES * 2]; // since the last update
    int changeCount_ = 0;
    Control *previousFocus_ = nullptr; // the focus before the current one: a scope's opener when
                                       // code focused inside it before it opened
    Control *refocus_ = nullptr;       // a freed scope's opener, focused at the next update

    Control *focus_ = nullptr;
    Control *touched_ = nullptr;   // the control the current touch began on
    Control *autofocus_ = nullptr; // the first autofocus control to enter the tree since the last update
    GuiInput *peer_ = nullptr;     // pairWith
};
