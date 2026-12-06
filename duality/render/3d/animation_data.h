// AnimationData: one of a model's animations, for one skeleton (docs/learning/3d.html, section 5m). The
// converter samples a glTF animation at a fixed rate (import setting "animationFps", 15 by default)
// and stores every bone's model-space pose at each sample; a frame between two samples is the two
// blended (blendPoses), so a lower rate costs less ROM and moves as smoothly, only fast snaps lose
// their edge.
//
// A looping animation's last sample blends back into its first; one that doesn't loop holds its
// last sample, which is the glTF animation's end.

#pragma once

#include "duality/render/3d/bone_pose.h"

#include <cstdint>

struct AnimationData
{
    const char *name;    // "walker/Walk": the model, then the glTF animation's name
    uint32_t id;         // core::hashName(name)
    uint32_t skeletonId; // the SkeletonData it poses
    int boneCount;       // that skeleton's
    int frameCount;      // samples
    int fps;             // samples a second
    bool loop;
    const BonePose *poses; // frameCount x boneCount, sample by sample

    // Bone `bone` at `frame` (in samples, fractions blend; within 0 .. frameCount - 1, or up to
    // frameCount when looping: past the last it blends into the first).
    BonePose pose(int bone, fx12 frame) const;
    // How long it plays, in samples: frameCount when looping (the last blends into the first),
    // frameCount - 1 when not (it ends on the last).
    int length() const { return loop ? frameCount : frameCount - 1; }

    // An animation by name or id (AnimationEntry: converted models). nullptr if there's none.
    static const AnimationData *find(uint32_t id);
    static const AnimationData *find(const char *name);
};

// A converted animation's entry, like SkeletonEntry.
class AnimationEntry
{
public:
    explicit AnimationEntry(const AnimationData &animation);
    AnimationEntry(const AnimationEntry &) = delete;
    AnimationEntry &operator=(const AnimationEntry &) = delete;
    ~AnimationEntry();

    static AnimationEntry *first();
    AnimationEntry *next() const { return next_; }
    const AnimationData &animation() const { return *animation_; }

private:
    const AnimationData *animation_;
    AnimationEntry *next_ = nullptr;
};
