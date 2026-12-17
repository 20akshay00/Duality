// SpringArm3D: an arm along the node's +z whose children sit at its end, pulled in when a ray along it
// meets a body (Godot's SpringArm3D; G6 in docs/engine-gaps-plan.md). Made for a follow camera that must
// not pass through walls. One ray and a margin, not a swept sphere: in the look test (melonDS) a sphere
// cost 1.1 ms a frame on average, 3 ms at worst; the ray, through castMesh's own ray path, 0.23 ms and
// 0.64 ms.
//
// It is placed in the tree's transform pass (propagate), like BoneAttachment3D: after every node's
// process(), so the arm starts from where its parents are this frame and its children are moved before
// they propagate. The ray is PhysicsServer3D::raycast, which sees bodies where the last overlap pass left
// them: a moving body blocks the arm a frame late; walls don't move.

#pragma once

#include "duality/nodes/3d/node3d.h"
#include "duality/nodes/3d/physics/collision_object3d.h"
#include "duality/nodes/object/node_ref.h"

/// An arm that holds its children at its end and pulls them in when something is in the way: a camera
/// behind the player that stays out of walls.
///
/// The arm reaches `springLength` metres along the node's +z (behind it, as a camera looks along -z).
/// Each frame a ray goes from the node to the arm's end; if it meets a body on `mask`, the arm stops
/// `margin` short of it. Its children's positions are set to the arm's end every frame (their rotations
/// are kept), so give a camera child a rotation only.
///
///     { "name": "Arm", "type": "SpringArm3D", "parent": "CameraRig",
///       "props": { "position": [0, 0.8, 0], "rotation": [-9, 0, 0], "springLength": 4,
///                  "exclude": "../../Player" } },
///     { "name": "Camera", "type": "Camera3D", "parent": "CameraRig/Arm", "props": { "current": true } }
///
/// Put the node where the camera should never be cut off from, such as the player's chest, inside the
/// level. Set `exclude` to the player, so the arm isn't blocked by the body it follows. Only physics
/// bodies stop it (not areas). Only the line of the arm is checked: a wall running alongside it, closer
/// than the camera's `zNear`, can still be cut away.
///
/// Costs one ray a frame: in the look test, against its ruin, 0.23 ms on average and 0.64 ms at worst on
/// the DS. A longer arm crosses more of a level and costs more.
class SpringArm3D : public Node3D
{
    DL_NODE(SpringArm3D, Node3D)

public:
    /// How far the arm reaches along the node's +z when nothing is in the way, in metres (0 to under 64).
    /// @range 0 16 0.1
    fx12 springLength = 1;
    /// How far short of a wall the arm's end stops, in metres. For a camera, at least its `zNear`, or the
    /// wall behind it comes inside the near plane and is cut away.
    /// @range 0 2 0.05
    fx12 margin = 0.25;
    /// The physics layers that stop the arm (bits).
    /// @flags layers
    int mask = 1;
    /// A body the arm passes through: the one it follows.
    NodeRef<CollisionObject3D> exclude;
    /// How much of the way back to its full length the arm gets each frame once the way is clear (1: at
    /// once). Pulling in is always at once, so a wall never shows in front of the camera.
    /// @range 0.02 1 0.02
    fx12 extendEase = 1;

    /// How long the arm is now, in metres: `springLength`, or less while something is in the way.
    fx12 currentLength() const { return current_; }

protected:
    void engineEnterTree() override;
    InheritedState propagate(InheritedState fromParent) override;

private:
    fx12 current_ = 0; // the arm's length now, in metres
};
