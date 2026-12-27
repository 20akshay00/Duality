#include "duality/core/math/scalar/intrinsics.h"
DL_ARM_FILE // per bone: quaternion products, 64-bit

#include "duality/nodes/3d/skeleton/skeleton3d.h"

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

void Skeleton3D::checkSkeleton(const AnimationData *animation) const
{
    DL_ASSERT(!animation || (data() && animation->skeletonId == data()->id),
              "'%s': animation '%s' is for another skeleton", name(), animation->name);
}

void Skeleton3D::showAnimation(const AnimationData &animation, fx12 frame)
{
    showBaseBlend(nullptr, 0, &animation, frame, 1);
}

void Skeleton3D::showBlend(const AnimationData *from, fx12 fromFrame, const AnimationData &to, fx12 toFrame,
                           fx12 weight)
{
    showBaseBlend(from, fromFrame, &to, toFrame, weight);
}

void Skeleton3D::showBaseBlend(const AnimationData *from, fx12 fromFrame, const AnimationData *to, fx12 toFrame,
                               fx12 weight)
{
    checkSkeleton(to);
    weight = weight < 0 ? fx12(0) : weight > 1 ? fx12(1) : weight;
    if (weight < 1)
        checkSkeleton(from);
    else
        from = nullptr; // all `to`: nothing to blend
    base_ = {from, to, fromFrame, toFrame, weight};
    forgetCarry();
}

void Skeleton3D::showMasked(const Node &owner, int maskBone, const AnimationData *from, fx12 fromFrame,
                            const AnimationData *to, fx12 toFrame, fx12 weight)
{
    DL_ASSERT(!maskedOwner_ || maskedOwner_ == &owner,
              "'%s': '%s' and '%s' both have a bone mask on it (one masked AnimationPlayer a skeleton)", name(),
              maskedOwner_->name(), owner.name());
    const SkeletonData *skeleton = data();
    DL_ASSERT(skeleton && maskBone >= 0 && maskBone < skeleton->boneCount, "'%s': no bone %d to mask", name(),
              maskBone);
    checkSkeleton(from);
    checkSkeleton(to);
    maskedOwner_ = &owner;
    if (maskBone != maskBone_)
    {
        // Bone k is masked if maskBone is k or one of its ancestors (parents can come after children).
        maskBone_ = maskBone;
        joinBone_ = skeleton->parents[maskBone];
        maskBits_ = 0;
        for (int bone = 0; bone < skeleton->boneCount; bone++)
            for (int up = bone; up >= 0; up = skeleton->parents[up])
                if (up == maskBone)
                {
                    maskBits_ |= 1u << bone;
                    break;
                }
    }
    weight = weight < 0 ? fx12(0) : weight > 1 ? fx12(1) : weight;
    masked_ = {weight < 1 ? from : nullptr, to, fromFrame, toFrame, weight};
    forgetCarry();
}

void Skeleton3D::hideMasked(const Node &owner)
{
    if (maskedOwner_ != &owner)
        return;
    maskedOwner_ = nullptr;
    maskBits_ = 0;
    maskBone_ = -1;
    forgetCarry();
}

BonePose Skeleton3D::LayerPose::pose(int bone, const BonePose &below) const
{
    const BonePose now = to ? to->pose(bone, toFrame) : below;
    if (weight >= 1)
        return now;
    const BonePose before = from ? from->pose(bone, fromFrame) : below;
    return blendPoses(before, now, weight);
}

BonePose Skeleton3D::basePose(int bone) const
{
    return base_.pose(bone, data()->rest[bone]);
}

BonePose Skeleton3D::bonePose(int bone) const
{
    if (!(maskBits_ >> bone & 1))
        return basePose(bone);
    // Only what the masked layer needs from below is worked out: the base's pose of this bone when
    // the layer blends with it.
    const bool needsBelow = (!masked_.to || (masked_.weight < 1 && !masked_.from));
    const BonePose below = needsBelow ? basePose(bone) : BonePose{};
    const BonePose layer = masked_.pose(bone, below);
    if (joinBone_ < 0)
        return layer;
    if (!carryValid_)
    {
        // The turn and shift taking the layer's join bone onto the base's: base = carry * layer.
        const BonePose baseJoin = basePose(joinBone_);
        const BonePose layerJoin = masked_.pose(joinBone_, baseJoin);
        carryTurn_ = (baseJoin.quaternion() * layerJoin.quaternion().inverse()).normalized();
        carryShift_ = baseJoin.origin() - carryTurn_ * layerJoin.origin();
        carryValid_ = true;
    }
    const Quaternion turn = carryTurn_ * layer.quaternion();
    const Vector3 at = carryShift_ + carryTurn_ * layer.origin();
    return {{int16_t(at.x.raw()), int16_t(at.y.raw()), int16_t(at.z.raw())},
            {int16_t(turn.x.raw()), int16_t(turn.y.raw()), int16_t(turn.z.raw()), int16_t(turn.w.raw())}};
}

Transform3D Skeleton3D::boneTransform(int bone) const
{
    Transform3D place = bonePose(bone).transform();
    place.origin = place.origin * (1 << data()->scaleShift); // poses are stored divided by 2^scaleShift
    return place;
}
