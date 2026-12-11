// Skeleton3D: a model's bones, posed (docs/learning/3d.html, section 5m; Godot's Skeleton3D). The skinned
// MeshInstance3Ds that are its children follow its bones: the 3D renderer puts the bones' matrices
// in the matrix stack before drawing them (renderer_3d.cpp, bone_pose.h).
//
// It shows the rest pose until an AnimationPlayer (or a script) chooses an animation and a frame;
// the bones are worked out only when a mesh is drawn, from the stored samples.
//
// Two layers (G4, docs/engine-gaps-plan.md): the base, and a masked one that an AnimationPlayer with
// a boneMask drives: a bone and every bone below it ("Spine": the upper body casting while the legs
// walk). Poses are in the model's space, so a masked bone taken as stored would ignore the base's
// hips bobbing and turning. The masked layer is re-rooted instead: the turn and shift taking the
// layer's pose of the mask's parent bone onto the base's pose of it move every masked bone, worked
// out once a frame (carry_). Cost: one quaternion product and one rotated vector per masked bone.

#pragma once

#include "duality/nodes/3d/node3d.h"
#include "duality/render/3d/animation_data.h"
#include "duality/render/3d/skeleton_data.h"

/// The bones of an animated model; the skinned meshes under it follow them.
///
/// A model with an armature in Blender imports as a `Skeleton3D` holding its skinned `MeshInstance3D`s,
/// with an `AnimationPlayer` beside it that plays the model's animations. You rarely add one by hand:
/// place the model's scene as an instance and play its animations through the `AnimationPlayer`.
///
///     { "name": "Walker", "instance": "walker",
///       "overrides": { "AnimationPlayer": { "autoplay": "Walk" } } }
///
/// Without an animation it shows the model as it was exported (its rest pose). A skinned mesh is drawn
/// only under a `Skeleton3D` with its bones.
///
/// Each bone costs the CPU one small matrix for every skinned mesh drawn, each frame; a skeleton has at
/// most 30 bones (the 3D hardware's matrix stack holds them). The vertices themselves cost no more than
/// a still model's.
class Skeleton3D : public Node3D
{
    DL_NODE(Skeleton3D, Node3D)

public:
    /// Which bones: a model's skeleton, by name ("walker/Armature" from models/walker.glb). The model's
    /// converter sets it.
    const char *bones = "";

    /// The skeleton `bones` names (nullptr if there's none of that name).
    const SkeletonData *data() const;
    /// A bone's index by its name in Blender, or -1.
    int findBone(const char *name) const;

    /// Shows the model as it was exported (no animation).
    void showRest() { showBaseBlend(nullptr, 0, nullptr, 0, 1); }
    /// Shows `animation` at `frame` (in its samples; fractions blend two samples). An AnimationPlayer
    /// calls it every frame.
    void showAnimation(const AnimationData &animation, fx12 frame);
    /// Shows two animations blended: `from` at `fromFrame` (nullptr: the rest pose) with weight
    /// 1 - `weight`, `to` at `toFrame` with `weight` (0 to 1). An AnimationPlayer calls it while it
    /// crossfades.
    void showBlend(const AnimationData *from, fx12 fromFrame, const AnimationData &to, fx12 toFrame, fx12 weight);
    /// Shows two animations blended on the base layer, like `showBlend`, where `to` may be nullptr: the
    /// rest pose (fading an animation out).
    void showBaseBlend(const AnimationData *from, fx12 fromFrame, const AnimationData *to, fx12 toFrame, fx12 weight);

    /// Poses `maskBone` and every bone below it from a second layer over the base: `from` at
    /// `fromFrame` blended into `to` at `toFrame` by `weight` (0 to 1), where nullptr is the base's pose
    /// (fading in or out). The masked bones stay joined to the base at the mask's parent bone. One
    /// owner (an AnimationPlayer with a `boneMask`) per skeleton: a second stops the game.
    void showMasked(const Node &owner, int maskBone, const AnimationData *from, fx12 fromFrame,
                    const AnimationData *to, fx12 toFrame, fx12 weight);
    /// Hands the masked bones back to the base layer (`owner`: as given to showMasked).
    void hideMasked(const Node &owner);

    // Bone `bone`'s pose now, in the model's stored space (bone_pose.h).
    BonePose bonePose(int bone) const;
    // Bone `bone`'s place now, in this node's space (metres): what a BoneAttachment3D follows.
    Transform3D boneTransform(int bone) const;

private:
    // What one layer shows: `from` blended into `to` by `weight` (0 to 1). nullptr is what lies
    // below: the rest pose for the base, the base for the masked layer.
    struct LayerPose
    {
        const AnimationData *from = nullptr, *to = nullptr;
        fx12 fromFrame = 0, toFrame = 0;
        fx12 weight = 1;
        BonePose pose(int bone, const BonePose &below) const;
    };
    BonePose basePose(int bone) const;
    void checkSkeleton(const AnimationData *animation) const;
    void forgetCarry() { carryValid_ = false; }

    mutable const char *resolvedName_ = nullptr; // the `bones` text data_ was found for
    mutable const SkeletonData *data_ = nullptr;
    LayerPose base_;
    // The masked layer: its owner (nullptr: off), the bones it poses (bit k: bone k), the mask's
    // parent bone where it joins the base (-1: the mask starts at a root, nothing to join).
    LayerPose masked_;
    const Node *maskedOwner_ = nullptr;
    int maskBone_ = -1;
    uint32_t maskBits_ = 0;
    int joinBone_ = -1;
    // The turn and shift (model's stored space) taking the masked layer's join bone onto the base's,
    // worked out on the first bone asked for after the layers change.
    mutable bool carryValid_ = false;
    mutable Quaternion carryTurn_{};
    mutable Vector3 carryShift_{};
};
