#include "duality/nodes/2d/effects/layer_effect.h"

#include "duality/core/assert.h"
#include "duality/nodes/2d/canvas/background2d.h"
#include "duality/nodes/2d/canvas/label.h"
#include "duality/nodes/2d/canvas/tile_map_layer.h"

DL_TYPE(LayerEffect);

void LayerEffect::engineEnterTree()
{
    const Node *p = parent();
    // A Camera3D shows the 3D picture (named through the registry: 2D nodes don't include 3D ones).
    static const TypeInfo *camera3D = registry::find("Camera3D");
    DL_ASSERT(p && (p->as<Background2D>() || p->as<TileMapLayer>() || p->as<Label>() ||
                    (camera3D && p->type().inherits(*camera3D))),
              "'%s': a layer effect changes the layer its parent shows: make it the child of a Background2D, a "
              "TileMapLayer, a Label or a Camera3D (for the whole screen: a ScreenEffect under a ScreenEnvironment)",
              name());
    Node2D::engineEnterTree();
}

bool LayerEffect::parentRepeats() const
{
    if (const Background2D *b = parent() ? parent()->as<Background2D>() : nullptr)
        return b->repeat;
    if (const TileMapLayer *t = parent() ? parent()->as<TileMapLayer>() : nullptr)
        return t->repeat;
    return false;
}
