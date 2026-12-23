// Node3D: a node with a position, rotation and scale in the 3D world (docs/learning/3d.html, section 5f).
//
// The local transform (position / rotation / scale) is relative to the nearest Node3D ancestor;
// the scene tree combines them once per frame, after process(), parents first:
//     global(child) = global(parent) * local(child)
// The basis is rebuilt from the three fields each time, never accumulated (rotations are good to
// about 0.1 %: turning a basis a little every frame would drift; turning an angle doesn't).
//
// Axes and units are Godot's: right-handed, y up, -z forward, 1 unit = 1 metre. Rotations are
// EulerAngles (binary radians per axis, applied YXZ), shown in degrees in scene files and the editor.
//
// propagate() skips the product when nothing it depends on changed (the three fields, and the parent's
// global transform, known by its stamp): most of a level stands still. The comparison catches every
// writer (scripts, tweens, animations, the editor) without a setter.
//
// Visibility is shared with 2D: a node is visible in the tree if it and its ancestors (2D or 3D)
// are. Inside process(), globalTransform() and isVisibleInTree() are from the end of the previous
// frame, as for Node2D.

#pragma once

#include "duality/core/math/linalg/transform3d.h"
#include "duality/nodes/object/node.h"

// A drawn node's global basis split into a rotation and a scale along its axes, kept for the 3D renderer
// (renderer_3d::meshMatrix). The split costs 3 square roots and 9 divisions, so it is redone only when the
// node's transformStamp() changes.
struct RotationScaleCache
{
    uint32_t stamp = 0; // the transformStamp() it was split at (0: never)
    bool valid = false; // false: a zero scale on an axis, nothing to draw
    Basis rotation;
    Vector3 scale;
};

/// A node with a position, rotation and scale in the 3D world, relative to its parent.
///
/// The base of everything 3D: cameras, meshes and lights. Its children move, turn and scale with it, so
/// a plain Node3D groups things that move together, or serves as a pivot: a camera placed as its child a
/// few metres back swings round it when it turns. Units are metres: x to the right, y up, -z forward
/// (where an unturned camera looks).
///
/// `position` is in metres from the parent, `scale` stretches along the node's own axes, and `rotation`
/// is in degrees in scene files and the editor (in code, binary radians: 32768 is a full turn; applied z
/// first, then x, then y). `lookAt()` turns the node to face a point. To spin something, change its
/// angle each frame:
///
///     rotation.y = (rotation.y + 256) & 0x7FFF;   // 256 is about 2.8 degrees a frame
///
/// `globalTransform()` and `globalPosition()` give the node's place in the world. They are updated once a
/// frame after `process()`, so inside `process()` they are where the node was at the end of the previous
/// frame. Hiding a node (`visible`) hides everything below it, 2D or 3D; a 2D node under a 3D one is
/// placed as if the 3D node weren't there.
///
/// The DS has no floating point: positions and scales are fixed point (`fx12`, steps of 1/4096 metre),
/// and rotations are good to about 0.1 %.
class Node3D : public Node
{
    DL_NODE(Node3D, Node)

public:
    /// Where the node is, in metres, relative to its parent (in the world for a node without a 3D
    /// parent).
    Vector3 position;
    /// How far the node is turned about its x, y and z axes: degrees in scene files and the editor (in
    /// code, binary radians: 32768 is a full turn). Applied z first, then x, then y.
    EulerAngles rotation;
    /// How much the node is stretched along its own axes (1: as is). Children are scaled with it.
    Vector3 scale{1, 1, 1};
    /// Whether the node and its children are drawn. Hidden nodes still run process().
    bool visible = true;

    /// The node's position, rotation and scale relative to its parent, as one transform.
    constexpr Transform3D localTransform() const { return Transform3D::fromPositionEulerScale(position, rotation, scale); }

    /// The node's position, rotation and scale in the world, combined from its own and its ancestors'.
    ///
    /// Updated once per frame after process(): inside process() it is where the node was at the end of
    /// the previous frame. A node added to the tree has it at once.
    const Transform3D &globalTransform() const { return globalTransform_; }
    /// Where the node is in the world, in metres (the origin of globalTransform()).
    Vector3 globalPosition() const { return globalTransform_.origin; }
    /// Whether the node is drawn: it and all its ancestors are visible (as of the end of the previous
    /// frame).
    bool isVisibleInTree() const { return visibleInTree_; }

    /// Turns the node so that its forward (-z) points at `target`, a point in the world, with its up
    /// as close to `up` as it can be. Keeps its scale.
    ///
    /// Uses the global positions from the end of the previous frame. The target must not be where the
    /// node is, nor straight along `up` from it.
    void lookAt(Vector3 target, Vector3 up = Vector3::UP);

    // The nearest Node3D ancestor's global transform (identity without one).
    const Transform3D &parentTransform() const;

    // Changes whenever globalTransform() does (0: never placed), so a cache keyed on it is rebuilt
    // only when the node moved (the renderer's matrices, the physics servers' world shapes).
    uint32_t transformStamp() const { return transformStamp_; }
    // Whether position, rotation or scale changed since the last propagate (or it never ran): if not,
    // globalTransform() is parentTransform() * localTransform() without the product.
    bool movedSincePropagate() const
    {
        return transformStamp_ == 0 || position != builtPosition_ || rotation != builtRotation_ || scale != builtScale_;
    }

protected:
    InheritedState propagate(InheritedState fromParent) override;
    InheritedState passedToChildren() const override;
    // For a node placed by something else (BoneAttachment3D), in its propagate() after this one's.
    void replaceGlobalTransform(const Transform3D &global);

private:
    Transform3D globalTransform_;
    // What globalTransform_ was built from: propagate() rebuilds it only when one of these changed.
    Vector3 builtPosition_;
    EulerAngles builtRotation_;
    Vector3 builtScale_;
    const Node3D *builtParent_ = nullptr; // the nearest Node3D above at the time (reparenting changes it)
    uint32_t builtParentStamp_ = 0;
    uint32_t transformStamp_ = 0;
    bool visibleInTree_ = true;
};
