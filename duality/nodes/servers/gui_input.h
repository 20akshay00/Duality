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

    Control *focus_ = nullptr;
    Control *touched_ = nullptr;   // the control the current touch began on
    Control *autofocus_ = nullptr; // the first autofocus control to enter the tree since the last update
    GuiInput *peer_ = nullptr;     // pairWith
};
