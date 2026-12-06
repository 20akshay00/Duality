// Skeleton3D: a model's bones, posed (docs/learning/3d.html, section 5m; Godot's Skeleton3D). The skinned
// MeshInstance3Ds that are its children follow its bones: the 3D renderer puts the bones' matrices
// in the matrix stack before drawing them (renderer_3d.cpp, bone_pose.h).
//
// It shows the rest pose until an AnimationPlayer (or a script) chooses an animation and a frame;
// the bones are worked out only when a mesh is drawn, from the stored samples.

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
    void showRest() { animation_ = nullptr; fading_ = false; }
    /// Shows `animation` at `frame` (in its samples; fractions blend two samples). An AnimationPlayer
    /// calls it every frame.
    void showAnimation(const AnimationData &animation, fx12 frame);
    /// Shows two animations blended: `from` at `fromFrame` (nullptr: the rest pose) with weight
    /// 1 - `weight`, `to` at `toFrame` with `weight` (0 to 1). An AnimationPlayer calls it while it
    /// crossfades.
    void showBlend(const AnimationData *from, fx12 fromFrame, const AnimationData &to, fx12 toFrame, fx12 weight);

    // Bone `bone`'s pose now, in the model's stored space (bone_pose.h).
    BonePose bonePose(int bone) const;
    // Bone `bone`'s place now, in this node's space (metres): what a BoneAttachment3D follows.
    Transform3D boneTransform(int bone) const;

private:
    mutable const char *resolvedName_ = nullptr; // the `bones` text data_ was found for
    mutable const SkeletonData *data_ = nullptr;
    const AnimationData *animation_ = nullptr;
    fx12 frame_ = 0;
    // While crossfading: the animation fading out (nullptr: the rest pose), its frame, and the weight
    // of animation_ (0 to 1).
    bool fading_ = false;
    const AnimationData *fadeFrom_ = nullptr;
    fx12 fadeFromFrame_ = 0;
    fx12 fadeWeight_ = 0;
};
