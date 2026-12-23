#include "duality/core/math/scalar/intrinsics.h"
DL_ARM_FILE // the transform products: 64-bit

#include "duality/nodes/3d/node3d.h"

DL_TYPE(Node3D,
        DL_FIELD(position),
        DL_FIELD(rotation),
        DL_FIELD(scale),
        DL_FIELD(visible));

const Transform3D &Node3D::parentTransform() const
{
    static const Transform3D IDENTITY{};
    for (const Node *n = parent(); n; n = n->parent())
        if (const Node3D *n3 = n->as<Node3D>())
            return n3->globalTransform_;
    return IDENTITY;
}

namespace
{
// A new stamp for every changed global transform, unique across nodes, so a node freed and another
// built at its address can't pass for its old parent. Never 0 ("never placed").
uint32_t nextTransformStamp()
{
    static uint32_t last = 0;
    if (++last == 0)
        ++last;
    return last;
}
} // namespace

void Node3D::replaceGlobalTransform(const Transform3D &global)
{
    globalTransform_ = global;
    transformStamp_ = nextTransformStamp();
}

InheritedState Node3D::propagate(InheritedState fromParent)
{
    // Parents propagate first, so the nearest 3D ancestor's global transform is this frame's.
    const Node3D *above = fromParent.node3d;
    const uint32_t aboveStamp = above ? above->transformStamp_ : 0;
    if (transformStamp_ == 0 || above != builtParent_ || aboveStamp != builtParentStamp_ ||
        position != builtPosition_ || rotation != builtRotation_ || scale != builtScale_)
    {
        static const Transform3D IDENTITY{};
        globalTransform_ = (above ? above->globalTransform_ : IDENTITY) * localTransform();
        builtPosition_ = position;
        builtRotation_ = rotation;
        builtScale_ = scale;
        builtParent_ = above;
        builtParentStamp_ = aboveStamp;
        transformStamp_ = nextTransformStamp();
    }
    visibleInTree_ = fromParent.visible && visible;
    fromParent.visible = visibleInTree_; // the 2D state passes through to 2D children
    fromParent.node3d = this;
    return fromParent;
}

InheritedState Node3D::passedToChildren() const
{
    InheritedState state = receivedFromParent();
    state.visible = visibleInTree_;
    state.node3d = this;
    return state;
}

void Node3D::lookAt(Vector3 target, Vector3 up)
{
    const Basis global = Basis::lookingAt(target - globalPosition(), up);
    rotation = (parentTransform().basis.orthonormalized().transposed() * global).getEuler();
}
