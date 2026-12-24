#include "duality/nodes/2d/physics/area2d.h"

#include "duality/nodes/tree/scene_tree.h"

DL_TYPE(Area2D,
        DL_SIGNAL(areaEntered),
        DL_SIGNAL(areaExited),
        DL_SIGNAL(bodyEntered),
        DL_SIGNAL(bodyExited),
        DL_SIGNAL(tilesEntered),
        DL_SIGNAL(tilesExited));

int Area2D::tilesTouched(const TileMapLayer &layer, MapCell *out, int capacity) const
{
    return isInsideTree() ? tree()->physics().areaTilesTouched(*this, layer, out, capacity) : 0;
}
