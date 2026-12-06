#include "duality/nodes/2d/canvas/tile_map_layer.h"

#include "duality/core/assert.h"
#include "duality/nodes/tree/scene_tree.h"

#include <initializer_list>

DL_TYPE(TileMapLayer,
        DL_ACCESSOR(map, map, setMap),
        DL_ACCESSOR(screens, screens, setScreens),
        DL_FIELD(layer),
        DL_FIELD(repeat),
        DL_FIELD(collisionEnabled),
        DL_FIELD(collisionLayer));

void TileMapLayer::engineEnterTree()
{
    Node2D::engineEnterTree();
    acquireImage();
    tree()->physics().addTileLayer(*this);
}

void TileMapLayer::engineExitTree()
{
    tree()->physics().removeTileLayer(*this);
    releaseImage();
    Node2D::engineExitTree();
}

void TileMapLayer::setMap(const TileMapData *map)
{
    if (map == map_)
        return;
    DL_ASSERT(!map || map->tileSet().image().isBackground(),
              "'%s': tile set '%s' has no background image", name(), map->tileSet().name());
    releaseImage();
    map_ = map;
    if (isInsideTree())
        acquireImage();
}

void TileMapLayer::setScreens(Screens screens)
{
    if (screens == screens_)
        return;
    releaseImage();
    screens_ = screens;
    if (isInsideTree())
        acquireImage();
}

void TileMapLayer::acquireImage()
{
    if (acquired_ || !map_)
        return;
    for (Engine screen : {Engine::Main, Engine::Sub})
        if (includes(screens_, screen))
            map_->tileSet().image().acquire(screen);
    acquired_ = true;
}

void TileMapLayer::releaseImage()
{
    if (!acquired_)
        return;
    for (Engine screen : {Engine::Main, Engine::Sub})
        if (includes(screens_, screen))
            map_->tileSet().image().release(screen);
    acquired_ = false;
}

// --- Map coordinates -------------------------------------------------------------------------

MapCell TileMapLayer::localToMap(Vector2 local) const
{
    const int size = map_ ? map_->tileSet().tileSize() : 8;
    return {local.x.floorToInt() >= 0 ? local.x.floorToInt() / size : (local.x.floorToInt() - size + 1) / size,
            local.y.floorToInt() >= 0 ? local.y.floorToInt() / size : (local.y.floorToInt() - size + 1) / size};
}

Vector2 TileMapLayer::mapToLocal(MapCell cell) const
{
    const int size = map_ ? map_->tileSet().tileSize() : 8;
    return {fx12(cell.x * size) + fx12(size) / 2, fx12(cell.y * size) + fx12(size) / 2};
}

MapCell TileMapLayer::worldToMap(Vector2 world) const
{
    return localToMap(world - parentTransform() * position);
}

int TileMapLayer::cellTile(MapCell cell) const
{
    return map_ ? tile_cell::tile(map_->cell(cell.x, cell.y)) : -1;
}

TileData TileMapLayer::cellTileData(MapCell cell) const
{
    const int tile = cellTile(cell);
    return tile >= 0 ? TileData(&map_->tileSet(), tile) : TileData();
}

bool TileMapLayer::cellFlipX(MapCell cell) const
{
    return map_ && (map_->cell(cell.x, cell.y) & tile_cell::FLIP_X);
}

bool TileMapLayer::cellFlipY(MapCell cell) const
{
    return map_ && (map_->cell(cell.x, cell.y) & tile_cell::FLIP_Y);
}
