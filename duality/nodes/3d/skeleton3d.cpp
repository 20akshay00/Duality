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
}

BonePose Skeleton3D::bonePose(int bone) const
{
    if (animation_)
        return animation_->pose(bone, frame_);
    return data()->rest[bone];
}
