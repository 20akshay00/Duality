#include "duality/nodes/2d/layer_effect.h"

#include "duality/core/assert.h"
#include "duality/nodes/2d/background2d.h"
#include "duality/nodes/2d/label.h"
#include "duality/nodes/2d/tile_map_layer.h"

DL_TYPE(LayerEffect);

void LayerEffect::engineEnterTree()
{
    const Node *p = parent();
    DL_ASSERT(p && (p->as<Background2D>() || p->as<TileMapLayer>() || p->as<Label>()),
              "'%s': a layer effect changes the layer its parent shows: make it the child of a Background2D, a "
              "TileMapLayer or a Label (for the whole screen: a ScreenEffect under a ScreenEnvironment)",
              name());
    Node2D::engineEnterTree();
}
