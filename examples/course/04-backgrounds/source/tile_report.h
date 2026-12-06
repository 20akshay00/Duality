// Tile counts (course chapter 4, site/onboarding/backgrounds.md): how many distinct 8x8 tiles each
// of a screen's two image layers needs, and their sum against the screen's pool of 1023. The
// numbers are the converter's (it stores each distinct tile once, mirrored copies included), read
// from the art the build made, so they are what is really in VRAM.

#pragma once

#include "duality/nodes/2d/canvas/background2d.h"
#include "duality/nodes/2d/canvas/label.h"
#include "duality/nodes/2d/canvas/tile_map_layer.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/render/2d/tile_map_data.h"
#include "duality/render/2d/tile_set.h"
#include "duality/render/textures/texture.h"

/// Shows how many tiles two image layers' nodes use, and how full the screen's tile pool is.
class TileReport : public Node
{
    DL_NODE(TileReport, Node)

public:
    /// One layer's node: a Background2D or a TileMapLayer.
    NodeRef<Node2D> first;
    /// The other layer's node.
    NodeRef<Node2D> second;
    /// Where each node's count goes.
    NodeRef<Label> counts;
    /// Where the pool's total goes.
    NodeRef<Label> total;

    void ready() override
    {
        const int a = tilesOf(*first), b = tilesOf(*second);
        counts->format("%s %d tiles, %s %d", first->name(), a, second->name(), b);
        total->format("%d of 1023 in the tile pool", a + b);
    }

private:
    static int tilesOf(const Node &node)
    {
        const Texture *image = nullptr;
        if (const Background2D *b = node.as<Background2D>())
            image = b->texture();
        else if (const TileMapLayer *t = node.as<TileMapLayer>())
            image = t->map() ? &t->map()->tileSet().image() : nullptr;
        return image && image->data() ? image->data()->tileCount : 0;
    }
};
