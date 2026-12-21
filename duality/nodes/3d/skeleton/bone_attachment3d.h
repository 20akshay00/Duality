// BoneAttachment3D: a node that follows one bone of its parent Skeleton3D (docs/learning/3d.html, section
// 5m; Godot's BoneAttachment3D). Its children (a sword's mesh, a light, a camera) move with the bone.
//
// It is placed in the tree's transform pass (propagate), which runs after every node's process():
// whatever the AnimationPlayer showed this frame is where it goes, never a frame late, whatever order
// the nodes are in. Its global transform is the skeleton's times the bone's exactly; its position and
// rotation are overwritten with the bone's, so a script reads where the bone is (its scale is not used).

#pragma once

#include "duality/nodes/3d/skeleton/skeleton3d.h"

/// Follows one bone of the skeleton it's under: put a sword in a hand, a hat on a head.
///
/// Add it as a child of a `Skeleton3D` (in an instanced model, make the instance editable, or add it
/// beside the instance's nodes) and name the bone as it is in Blender. Its children move with that bone
/// as the model animates.
///
///     { "name": "RightHand", "type": "BoneAttachment3D", "parent": "Walker/Skeleton3D",
///       "props": { "boneName": "Hand.R" } }
///
/// Its own position and rotation are set from the bone every frame (moving it by hand has no effect);
/// give its children an offset instead. Away from a `Skeleton3D` it stays where it is. An unknown bone
/// name stops the game with a message listing the skeleton's bones.
///
/// Costs the CPU one bone's pose and an angle conversion per frame.
class BoneAttachment3D : public Node3D
{
    DL_NODE(BoneAttachment3D, Node3D)

public:
    /// The bone it follows, by its name in Blender ("Hand.R").
    /// @bone
    const char *boneName = "";

    /// The bone's index in the skeleton, or -1 (not under a Skeleton3D, or no name).
    int bone() const;

protected:
    InheritedState propagate(InheritedState fromParent) override;

private:
    const Skeleton3D *skeleton() const;

    mutable const char *resolvedName_ = nullptr; // the `boneName` text bone_ was found for
    mutable const SkeletonData *resolvedFor_ = nullptr;
    mutable int bone_ = -1;
};
