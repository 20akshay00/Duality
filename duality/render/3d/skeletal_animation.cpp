#include "duality/core/math/scalar/intrinsics.h"
DL_ARM_FILE // per bone: blended poses, 64-bit products

// SkeletonData and AnimationData: their lookups and their entries' lists (skeleton_data.h,
// animation_data.h).

#include "duality/render/3d/animation_data.h"
#include "duality/render/3d/skeleton_data.h"

#include <cstring>

namespace {

constinit SkeletonEntry *skeletonList = nullptr;
constinit AnimationEntry *animationList = nullptr;

} // namespace

// --- SkeletonData ---

int SkeletonData::findBone(const char *bone) const
{
    for (int i = 0; i < boneCount; i++)
        if (std::strcmp(boneNames[i], bone) == 0)
            return i;
    return -1;
}

const SkeletonData *SkeletonData::find(uint32_t id)
{
    for (const SkeletonEntry *e = skeletonList; e; e = e->next())
        if (e->skeleton().id == id)
            return &e->skeleton();
    return nullptr;
}

const SkeletonData *SkeletonData::find(const char *name)
{
    for (const SkeletonEntry *e = skeletonList; e; e = e->next())
        if (std::strcmp(e->skeleton().name, name) == 0)
            return &e->skeleton();
    return nullptr;
}

SkeletonEntry::SkeletonEntry(const SkeletonData &skeleton) : skeleton_(&skeleton), next_(skeletonList)
{
    skeletonList = this;
}

SkeletonEntry::~SkeletonEntry()
{
    for (SkeletonEntry **link = &skeletonList; *link; link = &(*link)->next_)
        if (*link == this)
        {
            *link = next_;
            break;
        }
}

SkeletonEntry *SkeletonEntry::first() { return skeletonList; }

// --- AnimationData ---

BonePose AnimationData::pose(int bone, fx12 frame) const
{
    const int32_t raw = frame.raw() < 0 ? 0 : frame.raw();
    int sample = raw >> 12;
    const int32_t fraction = raw & 0xFFF;
    if (sample >= frameCount)
        sample = loop ? sample - hw::div32(sample, frameCount) * frameCount : frameCount - 1;
    const BonePose &a = poses[sample * boneCount + bone];
    if (fraction == 0)
        return a;
    int next = sample + 1;
    if (next >= frameCount)
    {
        if (!loop)
            return a;
        next = 0;
    }
    return blendPoses(a, poses[next * boneCount + bone], fx12::fromRaw(fraction));
}

const AnimationData *AnimationData::find(uint32_t id)
{
    for (const AnimationEntry *e = animationList; e; e = e->next())
        if (e->animation().id == id)
            return &e->animation();
    return nullptr;
}

const AnimationData *AnimationData::find(const char *name)
{
    for (const AnimationEntry *e = animationList; e; e = e->next())
        if (std::strcmp(e->animation().name, name) == 0)
            return &e->animation();
    return nullptr;
}

AnimationEntry::AnimationEntry(const AnimationData &animation) : animation_(&animation), next_(animationList)
{
    animationList = this;
}

AnimationEntry::~AnimationEntry()
{
    for (AnimationEntry **link = &animationList; *link; link = &(*link)->next_)
        if (*link == this)
        {
            *link = next_;
            break;
        }
}

AnimationEntry *AnimationEntry::first() { return animationList; }
