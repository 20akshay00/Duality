// Node2D: a node with a position, rotation and scale.
//
// The local transform (position/rotation/scale) is relative to the nearest
// Node2D ancestor. The scene tree combines them into a global transform once
// per frame, after process():
//     global(child) = global(parent) * local(child)
//
// Inside process(), globalTransform() is therefore the value from the end of
// the previous frame (decision D3 in docs/architecture.md).

#pragma once

#include "engine/scene/node.h"

class Node2D : public Node
{
public:
    Vec2 position;
    int rotation = 0;  // binary radians: 32768 = full turn, clockwise on screen
    Vec2 scale{1, 1};  // negative = flipped

    Transform2D localTransform() const { return Transform2D::fromTRS(position, rotation, scale); }

    const Transform2D &globalTransform() const { return global_; }
    Vec2 globalPosition() const { return global_.origin; }

protected:
    const Transform2D &propagateTransform(const Transform2D &parentGlobal) override
    {
        global_ = parentGlobal * localTransform();
        return global_;
    }

private:
    Transform2D global_;
};
