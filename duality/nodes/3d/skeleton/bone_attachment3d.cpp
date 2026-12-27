#include "duality/core/math/scalar/intrinsics.h"
DL_ARM_FILE // per attachment: a transform product and its angles

#include "duality/nodes/3d/skeleton/bone_attachment3d.h"

#include "duality/core/assert.h"

#include <cstring>

DL_TYPE(BoneAttachment3D,
        DL_FIELD(boneName));

const Skeleton3D *BoneAttachment3D::skeleton() const
{
    const Skeleton3D *s = parent() ? parent()->as<Skeleton3D>() : nullptr;
    return s && s->data() ? s : nullptr;
}

int BoneAttachment3D::bone() const
{
    const Skeleton3D *s = skeleton();
    if (!s || !boneName || !*boneName)
        return -1;
    const SkeletonData *data = s->data();
    if (resolvedName_ != boneName || resolvedFor_ != data) // found again when a script renames it
    {
        resolvedName_ = boneName;
        resolvedFor_ = data;
        bone_ = data->findBone(boneName);
        if (bone_ < 0)
        {
            char names[120] = "";
            for (int i = 0; i < data->boneCount && std::strlen(names) + 24 < sizeof names; i++)
            {
                std::strcat(names, i ? ", " : "");
                std::strncat(names, data->boneNames[i], 20);
            }
            DL_PANIC("'%s': skeleton '%s' has no bone '%s' (it has: %s)", name(), data->name, boneName, names);
        }
    }
    return bone_;
}

InheritedState BoneAttachment3D::propagate(InheritedState fromParent)
{
    const InheritedState out = Node3D::propagate(fromParent);
    const int b = bone();
    if (b >= 0)
    {
        const Transform3D place = skeleton()->boneTransform(b); // in the skeleton's space
        position = place.origin;
        rotation = place.basis.getEuler();
        replaceGlobalTransform(parentTransform() * place);
    }
    return out;
}
