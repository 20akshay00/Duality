#include "duality/nodes/2d/canvas/tile_map_layer.h"

#include "duality/core/assert.h"
#include "duality/nodes/tree/idle_frames.h"
#include "duality/nodes/tree/scene_tree.h"

#include <algorithm>
#include <cstring>
#include <initializer_list>

DL_TYPE(TileMapLayer,
        DL_ACCESSOR(map, map, setMap),
        DL_ACCESSOR(screens, screens, setScreens),
        DL_FIELD(layer),
        DL_FIELD(repeat),
        DL_FIELD(changeableCells),
        DL_FIELD(collisionEnabled),
        DL_FIELD(collisionLayer));

TileMapLayer::~TileMapLayer()
{
    releaseImage();
    if (copy_)
        copy_->~ChangeableCopy(); // its memory goes with the scene's
}

void TileMapLayer::engineEnterTree()
{
    Node2D::engineEnterTree();
    if (!copy_ || map_ == source_) // back in the tree: it keeps its changes
        copyMap();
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
    if (map == source_)
        return;
    DL_ASSERT(!map || map->tileSet().image().isBackground(),
              "'%s': tile set '%s' has no background image", name(), map->tileSet().name());
    releaseImage();
    source_ = map_ = map;
    if (isInsideTree())
    {
        copyMap();
        acquireImage();
    }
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

// --- Changing cells --------------------------------------------------------------------------

void TileMapLayer::resizeCopy(int columns, int rows)
{
    const int cells = columns * rows;
    BumpAllocator &memory = *tree()->sceneMemory_;
    if (!copy_)
        copy_ = memory.make<ChangeableCopy>();
    if (cells > copy_->capacity)
    {
        const size_t bytes = size_t(cells) * sizeof(uint16_t);
        DL_ASSERT(bytes <= memory.available(),
                  "'%s': a changeable map of %dx%d cells takes %u bytes of scene memory and %u are free (raise "
                  "the sceneMemory limit in Project Settings)",
                  name(), columns, rows, unsigned(bytes), unsigned(memory.available()));
        copy_->cells = memory.allocArray<uint16_t>(size_t(cells));
        copy_->capacity = cells;
    }
    copy_->data.emplace(*source_, columns, rows, copy_->cells, copy_->changes);
    copy_->changes.everythingChanged();
    map_ = &*copy_->data;
}

void TileMapLayer::copyMap()
{
    // The editor shows maps, it never changes them.
    if (!changeableCells || !source_ || tree()->editorMode())
        return;
    DL_ASSERT(!source_->streamed(),
              "'%s': map '%s' is read from the card in pieces, so its cells can't change: give it "
              "{ \"stream\": false } in maps/NAME.import.json, or turn changeableCells off",
              name(), source_->name());
    resizeCopy(source_->width(), source_->height());
    for (int y = 0; y < source_->height(); y++)
        for (int x = 0; x < source_->width(); x++)
            copy_->cells[y * source_->width() + x] = source_->cell(x, y);
}

void TileMapLayer::assertChangeable(const char *what) const
{
    DL_ASSERT(changeableCells, "'%s': %s needs changeableCells on (in the scene, or the layer's property in Tiled)",
              name(), what);
    DL_ASSERT(copy_ && map_ != source_, "'%s': %s needs the layer in the tree, with a map, and changeableCells on "
              "since it entered", name(), what);
}

bool TileMapLayer::setCell(MapCell cell, int tile, bool flipX, bool flipY)
{
    assertChangeable("setCell");
    DL_ASSERT(tile >= -1 && tile < map_->tileSet().tileCount(), "'%s': tile %d: tile set '%s' has 0 to %d (-1: none)",
              name(), tile, map_->tileSet().name(), map_->tileSet().tileCount() - 1);
    if (cell.x < 0 || cell.y < 0 || cell.x >= map_->width() || cell.y >= map_->height())
        return false;
    uint16_t &now = copy_->cells[cell.y * map_->width() + cell.x];
    const uint16_t wanted = tile < 0 ? 0 : tile_cell::make(tile, flipX, flipY);
    if (now == wanted)
        return true;
    now = wanted;
    copy_->changes.add({cell.x, cell.y, 1, 1});
    idle_frames::requestFrame();
    return true;
}

void TileMapLayer::fillCells(MapCell topLeft, int columns, int rows, int tile)
{
    assertChangeable("fillCells");
    DL_ASSERT(tile >= -1 && tile < map_->tileSet().tileCount(), "'%s': tile %d: tile set '%s' has 0 to %d (-1: none)",
              name(), tile, map_->tileSet().name(), map_->tileSet().tileCount() - 1);
    const int x0 = std::max(topLeft.x, 0), x1 = std::min(topLeft.x + columns, map_->width());
    const int y0 = std::max(topLeft.y, 0), y1 = std::min(topLeft.y + rows, map_->height());
    if (x0 >= x1 || y0 >= y1)
        return;
    const uint16_t wanted = tile < 0 ? 0 : tile_cell::make(tile);
    for (int y = y0; y < y1; y++)
        std::fill_n(copy_->cells + y * map_->width() + x0, x1 - x0, wanted);
    copy_->changes.add({x0, y0, x1 - x0, y1 - y0});
    idle_frames::requestFrame();
}

void TileMapLayer::makeEmptyMap(int columns, int rows)
{
    assertChangeable("makeEmptyMap");
    DL_ASSERT(columns > 0 && rows > 0, "'%s': a map of %dx%d cells", name(), columns, rows);
    resizeCopy(columns, rows);
    std::memset(copy_->cells, 0, size_t(columns * rows) * sizeof(uint16_t));
    idle_frames::requestFrame();
}
