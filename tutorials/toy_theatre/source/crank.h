#pragma once

#include "duality/core/input/input.h"
#include "duality/core/math/scalar/trig.h"
#include "duality/nodes/2d/canvas/node2d.h"
#include "duality/nodes/object/signal.h"

#include <algorithm>

/// A wheel on the bottom screen, turned with the stylus.
class Crank : public Node2D
{
    DL_NODE(Crank, Node2D)

public:
    /// How many turns take it from one end to the other.
    int turns = 2;
    /// Emitted as it turns, with how far it is: 0 to 1.
    Signal<fx12> moved;

    void process() override
    {
        const input::Touch &touch = input::touch();
        const fx12 x = touch.x - position.x, y = touch.y + 256 - position.y; // the bottom screen starts at y 256
        if (touch.pressed)
            held_ = x * x + y * y < 52 * 52;
        if (!touch.held)
            held_ = false;
        if (!held_)
            return;
        const int angle = atan2Fx(y, x); // a full turn is 32768
        if (!touch.pressed)
        {
            // The shorter way round from the last angle to this one.
            const int step = ((angle - last_ + 16384) & 32767) - 16384;
            turned_ = std::clamp(turned_ + step, 0, turns * 32768);
            rotation = turned_;
            moved.emit(fx12(turned_) / (turns * 32768));
        }
        last_ = angle;
    }

private:
    bool held_ = false;
    int last_ = 0;
    int turned_ = 0;
};
