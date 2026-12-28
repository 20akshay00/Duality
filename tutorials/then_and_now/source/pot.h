#pragma once

#include "duality/core/input/input.h"
#include "duality/nodes/2d/canvas/camera2d.h"
#include "duality/nodes/2d/canvas/node2d.h"
#include "duality/nodes/object/node_ref.h"

#include <algorithm>

/// A potted tree in the past, dragged with the stylus. The tree it became stands above it in the present.
/// The pot and the grown tree are its children, so both move with it.
class Pot : public Node2D
{
    DL_NODE(Pot, Node2D)

public:
    /// The camera, to know which part of the level the stylus touches.
    NodeRef<Camera2D> camera;
    /// The furthest left it goes, in world pixels.
    int minX = 0;
    /// The furthest right it goes, in world pixels.
    int maxX = 256;
    /// How fast it follows the stylus, in pixels per frame.
    fx12 speed = 2;

    void ready() override { start_ = position; }

    /// Goes back to where it began (connected to the gardener's fell), so it can't be left out of reach.
    void putBack()
    {
        position = start_;
        dragged_ = false;
    }

    void process() override
    {
        const input::Touch &touch = input::touch();
        const fx12 stylus = camera->screenCenter().x - 128 + touch.x;
        if (touch.pressed && touch.y > 110 && stylus > position.x - 24 && stylus < position.x + 24)
        {
            dragged_ = true;
            grip_ = position.x - stylus;
        }
        if (!touch.held)
            dragged_ = false;
        if (!dragged_)
            return;
        const fx12 goal = std::clamp(stylus + grip_, fx12(minX), fx12(maxX));
        position.x += std::clamp(goal - position.x, -speed, speed);
    }

private:
    Vector2 start_;
    bool dragged_ = false;
    fx12 grip_ = 0; // from the stylus to the pot's middle
};
