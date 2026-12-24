// HeldOver: the buttons and stylus as the pausable nodes see them, who don't run on every frame
// (nodes/tree/pausing.h; what is kept and what is dropped: PausableNodes, input.h). One for the console's
// own input (input.cpp) and one for each player of a game several consoles play (player_input.h).

#pragma once

#include "duality/core/input/input.h"

#include <cstdint>

namespace input {

struct HeldOver
{
    uint32_t held = 0, heldBefore = 0;
    Touch touch;
    bool ranBefore = true; // last frame, as update() found it

    // Once per frame, from the frame's own state. Steps `held`, `heldBefore` and `touch` if the nodes run.
    void update(PausableNodes nodes, uint32_t heldNow, uint32_t heldLast, const Touch &touchNow)
    {
        ranBefore = ran_;
        ran_ = nodes == PausableNodes::Run;
        if (nodes == PausableNodes::Paused)
        {
            pressed_ = 0;
            touchPressed_ = false;
            ignored_ = heldNow;
            touchIgnored_ = touchNow.held;
            return;
        }
        pressed_ |= heldNow & ~heldLast;
        touchPressed_ |= touchNow.pressed;
        if (nodes == PausableNodes::Held)
            return;

        // They run: the state steps once. A button pressed and let go meanwhile is down for this one frame,
        // and one let go and pressed again counts as pressed.
        heldBefore = (held | ignored_) & ~pressed_;
        held = heldNow | pressed_;
        const bool touchedBefore = touch.held || touchIgnored_;
        touch = touchNow;
        touch.held = touchNow.held || touchPressed_;
        touch.pressed = touchPressed_;
        touch.released = !touch.held && touchedBefore;
        pressed_ = ignored_ = 0;
        touchPressed_ = touchIgnored_ = false;
    }

    // Whether reading it gives what the frame's own state gives.
    bool sameAs(uint32_t heldNow, uint32_t heldLast, const Touch &touchNow) const
    {
        return ran_ && held == heldNow && heldBefore == heldLast && touch.held == touchNow.held &&
               touch.pressed == touchNow.pressed && touch.released == touchNow.released;
    }

private:
    uint32_t pressed_ = 0; // since they last ran
    uint32_t ignored_ = 0; // down on the last paused frame: held for them, but not newly pressed
    bool touchPressed_ = false, touchIgnored_ = false;
    bool ran_ = true;
};

} // namespace input
