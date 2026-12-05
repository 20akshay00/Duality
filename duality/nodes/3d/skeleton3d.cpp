#include "duality/nodes/3d/skeleton3d.h"

#include "duality/core/assert.h"

DL_TYPE(Skeleton3D,
        DL_FIELD(bones));

const SkeletonData *Skeleton3D::data() const
{
    if (resolvedName_ != bones) // found again when a script points `bones` elsewhere
    {
        resolvedName_ = bones;
        data_ = bones && *bones ? SkeletonData::find(bones) : nullptr;
    }
    return data_;
}

int Skeleton3D::findBone(const char *name) const
{
    const SkeletonData *skeleton = data();
    return skeleton ? skeleton->findBone(name) : -1;
}

void Skeleton3D::showAnimation(const AnimationData &animation, fx12 frame)
{
    const SkeletonData *skeleton = data();
    DL_ASSERT(skeleton && animation.skeletonId == skeleton->id, "'%s': animation '%s' is for another skeleton",
              name(), animation.name);
    animation_ = &animation;
    frame_ = frame;
    fading_ = false;
}

void Skeleton3D::showBlend(const AnimationData *from, fx12 fromFrame, const AnimationData &to, fx12 toFrame,
                           fx12 weight)
{
    showAnimation(to, toFrame);
    if (weight >= 1)
        return;
    DL_ASSERT(!from || from->skeletonId == data()->id, "'%s': animation '%s' is for another skeleton", name(),
              from->name);
    fading_ = true;
    fadeFrom_ = from;
    fadeFromFrame_ = fromFrame;
    fadeWeight_ = weight < 0 ? fx12(0) : weight;
}

BonePose Skeleton3D::bonePose(int bone) const
{
    const BonePose now = animation_ ? animation_->pose(bone, frame_) : data()->rest[bone];
    if (!fading_)
        return now;
    const BonePose before = fadeFrom_ ? fadeFrom_->pose(bone, fadeFromFrame_) : data()->rest[bone];
    return blendPoses(before, now, fadeWeight_);
}

Transform3D Skeleton3D::boneTransform(int bone) const
{
    Transform3D place = bonePose(bone).transform();
    place.origin = place.origin * (1 << data()->scaleShift); // poses are stored divided by 2^scaleShift
    return place;
}
