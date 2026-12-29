#pragma once

#include "duality/core/input/input.h"
#include "duality/nodes/2d/canvas/node2d.h"
#include "duality/nodes/object/signal.h"

#include <algorithm>

/// A rope on the bottom screen, pulled down with the stylus. It stays where it is let go.
class Rope : public Node2D
{
    DL_NODE(Rope, Node2D)

public:
    /// How far down it can be pulled, in pixels.
    int length = 80;
    /// Emitted as it is pulled, with how far it is: 0 to 1.
    Signal<fx12> moved;

    void ready() override { top_ = position.y; }

    void process() override
    {
        const input::Touch &touch = input::touch();
        const fx12 y = touch.y + 256; // the bottom screen starts at y 256
        if (touch.pressed)
        {
            const fx12 x = touch.x - position.x;
            held_ = x > -28 && x < 28 && y > position.y - 28 && y < position.y + 28;
            grip_ = position.y - y;
        }
        if (!touch.held)
            held_ = false;
        if (!held_)
            return;
        position.y = std::clamp(y + grip_, position.y, top_ + length); // down only
        moved.emit((position.y - top_) / length);
    }

private:
    bool held_ = false;
    fx12 top_ = 0, grip_ = 0;
};
