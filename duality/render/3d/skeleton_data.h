// SkeletonData: a model's bones, as the converter made them from a glTF skin (docs/learning/3d.html, section
// 5m; duality/asset_pipeline/models/model_converter.h). A Skeleton3D poses one; the skinned meshes under it were
// converted for it (Mesh::boneCount, their stored scale is its scaleShift).
//
// Bone k's matrix goes in matrix stack slot firstSlot() + k; the slot below the first holds the
// mesh's own matrix while the bones are made (renderer_3d.cpp). Hence at most MAX_BONES.

#pragma once

#include "duality/render/3d/bone_pose.h"

#include <cstdint>

struct SkeletonData
{
    static constexpr int MAX_BONES = 30; // the stack's 31 slots, one kept for the mesh's matrix

    const char *name; // "walker/Armature"
    uint32_t id;      // core::hashName(name)
    int boneCount;
    const char *const *boneNames; // Blender's bone names
    const int8_t *parents;        // each bone's parent, -1 for a root (BoneAttachment3D, the editor)
    const BonePose *rest;         // the pose without an animation (the model as exported)
    int scaleShift;               // poses and the skinned meshes' vertices are divided by 2^scaleShift

    int firstSlot() const { return 31 - boneCount; }
    // A bone's index by name, or -1.
    int findBone(const char *bone) const;

    // A skeleton by name or id (SkeletonEntry: converted models). nullptr if there's none.
    static const SkeletonData *find(uint32_t id);
    static const SkeletonData *find(const char *name);
};

// A converted skeleton's entry: the generated models.cpp makes one per skeleton (and the editor and
// the tools one per skeleton they convert at run time). Skeleton::find searches it while it lives.
class SkeletonEntry
{
public:
    explicit SkeletonEntry(const SkeletonData &skeleton);
    SkeletonEntry(const SkeletonEntry &) = delete;
    SkeletonEntry &operator=(const SkeletonEntry &) = delete;
    ~SkeletonEntry();

    static SkeletonEntry *first();
    SkeletonEntry *next() const { return next_; }
    const SkeletonData &skeleton() const { return *skeleton_; }

private:
    const SkeletonData *skeleton_;
    SkeletonEntry *next_ = nullptr;
};
