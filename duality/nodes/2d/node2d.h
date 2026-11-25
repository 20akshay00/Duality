// Node2D: a node with a position, rotation, scale and visibility.
//
// The local transform (position/rotation/scale) is relative to the nearest
// Node2D ancestor. The scene tree combines them into a global transform once
// per frame, after process():
//     global(child) = global(parent) * local(child)
//
// Visibility is inherited the same way: a node is visible in the tree only if
// it and all its Node2D ancestors are visible. Like Godot, it only affects
// drawing; hidden nodes still run process().
//
// Inside process(), globalTransform() and isVisibleInTree() are the values from
// the end of the previous frame (decision D3 in docs/architecture.md). A node
// added to the tree gets them at once, before onEnterTree() and ready().

#pragma once

#include "duality/nodes/object/node.h"

class Node2D : public Node
{
    DL_NODE(Node2D, Node)

public:
    Vector2 position;
    int rotation = 0;  // binary radians: 32768 = full turn, clockwise on screen
    Vector2 scale{1, 1};  // negative = flipped
    bool visible = true;

    constexpr Transform2D localTransform() const { return Transform2D::fromTRS(position, rotation, scale); }

    const Transform2D &globalTransform() const { return globalTransform_; }
    Vector2 globalPosition() const { return globalTransform_.origin; }
    bool isVisibleInTree() const { return visibleInTree_; }
    // The nearest Node2D ancestor's global transform (identity without one): with
    // localTransform(), where this node is now, even if it moved during this frame.
    const Transform2D &parentTransform() const;

protected:
    InheritedState propagate(InheritedState fromParent) override
    {
        globalTransform_ = *fromParent.transform * localTransform();
        visibleInTree_ = fromParent.visible && visible;
        return {&globalTransform_, visibleInTree_};
    }
    InheritedState passedToChildren() const override { return {&globalTransform_, visibleInTree_}; }

private:
    Transform2D globalTransform_;
    bool visibleInTree_ = true;
};
