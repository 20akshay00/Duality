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

InheritedState Node3D::propagate(InheritedState fromParent)
{
    // Parents propagate first, so the nearest 3D ancestor's global transform is this frame's.
    globalTransform_ = parentTransform() * localTransform();
    visibleInTree_ = fromParent.visible && visible;
    fromParent.visible = visibleInTree_; // the 2D state passes through to 2D children
    return fromParent;
}

InheritedState Node3D::passedToChildren() const
{
    InheritedState state = receivedFromParent();
    state.visible = visibleInTree_;
    return state;
}

void Node3D::lookAt(Vector3 target, Vector3 up)
{
    const Basis global = Basis::lookingAt(target - globalPosition(), up);
    rotation = (parentTransform().basis.orthonormalized().transposed() * global).getEuler();
}
