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

InheritedState Node2D::propagate(InheritedState fromParent)
{
    globalTransform_ = transformUnder(*fromParent.transform);
    visibleInTree_ = fromParent.visible && visible;
    modulateInTree_ = fromParent.modulate * modulate;
    const int own = mosaic < 1 ? 1 : mosaic > 16 ? 16 : mosaic;
    mosaicInTree_ = uint8_t(own > fromParent.mosaic ? own : fromParent.mosaic);
    clippedInTree_ = fromParent.clipped;
    return {&globalTransform_, visibleInTree_, modulateInTree_, mosaicInTree_, clippedInTree_, fromParent.clip,
            fromParent.node3d};
}
