#include "duality/nodes/2d/canvas/node2d.h"

DL_TYPE(Node2D,
        DL_FIELD(position),
        DL_ANGLE(rotation),
        DL_FIELD(scale),
        DL_FIELD(visible),
        DL_FIELD(modulate),
        DL_FIELD(selfModulate),
        DL_FIELD(mosaic),
        DL_FIELD(zIndex),
        DL_FIELD(zAsRelative),
        DL_FIELD(ySortEnabled),
        DL_FIELD(ySortOrigin));

const Transform2D &Node2D::parentTransform() const
{
    static const Transform2D IDENTITY{};
    for (const Node *n = parent(); n; n = n->parent())
        if (const Node2D *n2 = n->as<Node2D>())
            return n2->globalTransform_;
    return IDENTITY;
}
