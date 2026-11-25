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
// Draw order (docs/tilemaps.html, section 2): zIndex, added to the parent's when
// zAsRelative (Godot's z_index / z_as_relative). Higher is in front. A sprite's z
// against the two world layers' (BG2 / BG3) picks its hardware priority: in front
// of both, between them, or behind both. Equal z: later in the tree in front, or,
// under a node with ySortEnabled, lower on screen in front (its y + ySortOrigin,
// the "feet"; the children's subtrees move with them).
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
    int zIndex = 0;            // -32768..32767 once added up
    bool zAsRelative = true;   // add the parent's z
    bool ySortEnabled = false; // draw the children by their y
    int ySortOrigin = 0;       // pixels below the position that count as its y for y-sort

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
