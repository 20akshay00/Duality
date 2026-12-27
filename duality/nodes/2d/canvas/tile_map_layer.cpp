#include "duality/nodes/2d/canvas/tile_map_layer.h"

#include "duality/core/assert.h"
#include "duality/core/debug.h"
#include "duality/core/hash.h"
#include "duality/nodes/2d/canvas/any_map_changes.h"
#include "duality/nodes/tree/idle_frames.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/render/2d/map_chunk_cache.h"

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

template <class T>
T *TileMapLayer::allocCopyArray(int count, const char *what)
{
    BumpAllocator &memory = *tree()->sceneMemory_;
    const size_t bytes = size_t(count) * sizeof(T);
    DL_ASSERT(bytes <= memory.available(),
              "'%s': the %d %s of a changeable map take %u bytes of scene memory and %u are free (raise the "
              "sceneMemory limit in Project Settings)",
              name(), count, what, unsigned(bytes), unsigned(memory.available()));
    return memory.allocArray<T>(size_t(count));
}

void TileMapLayer::resizeCopy(int columns, int rows)
{
    const int cells = columns * rows;
    if (!copy_)
        copy_ = tree()->sceneMemory_->make<ChangeableCopy>();
    if (cells > copy_->capacity)
    {
        copy_->cells = allocCopyArray<uint16_t>(cells, "cells");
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
    if (source_->streamed())
    {
        copyStreamedMap();
        return;
    }
    resizeCopy(source_->width(), source_->height());
    copy_->madeEmpty = false;
    for (int y = 0; y < source_->height(); y++)
        for (int x = 0; x < source_->width(); x++)
            copy_->cells[y * source_->width() + x] = source_->cell(x, y);
}

void TileMapLayer::copyStreamedMap()
{
    if (!copy_)
        copy_ = tree()->sceneMemory_->make<ChangeableCopy>();
    copy_->data.reset(); // its chunks leave the cache while its slots still say where they are
    if (!copy_->overrides)
    {
        uint32_t *places = allocCopyArray<uint32_t>(DL_CHANGED_CELLS, "changed cells' places");
        uint16_t *cells = allocCopyArray<uint16_t>(DL_CHANGED_CELLS, "changed cells");
        copy_->overrides.emplace(places, cells, DL_CHANGED_CELLS);
    }
    copy_->overrides->clear();
    const int chunks = source_->chunkCols() * source_->chunkRows();
    if (chunks > copy_->slotCapacity)
    {
        copy_->slots = allocCopyArray<uint8_t>(chunks, "chunk slots");
        copy_->slotCapacity = chunks;
    }
    std::memset(copy_->slots, 0, size_t(chunks));
    copy_->fullLogged = copy_->madeEmpty = false;
    copy_->data.emplace(*source_, copy_->slots, *copy_->overrides, copy_->changes);
    copy_->changes.everythingChanged();
    map_ = &*copy_->data;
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
    bool changed = false;
    const bool written = writeCell(cell.x, cell.y, tile < 0 ? 0 : tile_cell::make(tile, flipX, flipY), changed);
    if (changed)
    {
        copy_->changes.add({cell.x, cell.y, 1, 1});
        idle_frames::requestFrame();
    }
    return written;
}

bool TileMapLayer::writeCell(int x, int y, uint16_t cell, bool &changed)
{
    if (!map_->streamed())
    {
        uint16_t &now = copy_->cells[y * map_->width() + x];
        changed = changed || now != cell;
        now = cell;
        return true;
    }
    const int chunk = (y >> map_chunks::SHIFT) * map_->chunkCols() + (x >> map_chunks::SHIFT);
    const int index = map_chunks::indexInChunk(x, y);
    const uint32_t place = CellOverrides::place(chunk, index);
    // The same tile again takes no room, where that is known without reading the card.
    if ((map_->cellLoaded(x, y) || copy_->overrides->find(place)) && map_->cell(x, y) == cell)
        return true;
    if (!copy_->overrides->set(place, cell))
    {
        if (!copy_->fullLogged)
            debug::log("'%s': %d cells of map '%s' have changed, the most it can hold; other cells keep their tile "
                       "(Project Settings > Engine limits > Changed cells)",
                       name(), copy_->overrides->capacity(), map_->name());
        copy_->fullLogged = true;
        return false;
    }
    MapChunkCache::instance().overwrite(*map_, chunk, index, cell);
    changed = true;
    return true;
}

bool TileMapLayer::fillCells(MapCell topLeft, int columns, int rows, int tile)
{
    assertChangeable("fillCells");
    DL_ASSERT(tile >= -1 && tile < map_->tileSet().tileCount(), "'%s': tile %d: tile set '%s' has 0 to %d (-1: none)",
              name(), tile, map_->tileSet().name(), map_->tileSet().tileCount() - 1);
    const int x0 = std::max(topLeft.x, 0), x1 = std::min(topLeft.x + columns, map_->width());
    const int y0 = std::max(topLeft.y, 0), y1 = std::min(topLeft.y + rows, map_->height());
    if (x0 >= x1 || y0 >= y1)
        return true;
    const uint16_t wanted = tile < 0 ? 0 : tile_cell::make(tile);
    const bool streamed = map_->streamed();
    bool changed = !streamed, allWritten = true;
    for (int y = y0; y < y1; y++)
    {
        if (!streamed)
            std::fill_n(copy_->cells + y * map_->width() + x0, x1 - x0, wanted);
        for (int x = x0; streamed && x < x1; x++)
            allWritten = writeCell(x, y, wanted, changed) && allWritten;
    }
    if (changed)
    {
        copy_->changes.add({x0, y0, x1 - x0, y1 - y0});
        idle_frames::requestFrame();
    }
    return allWritten;
}

void TileMapLayer::makeEmptyMap(int columns, int rows)
{
    assertChangeable("makeEmptyMap");
    DL_ASSERT(columns > 0 && rows > 0, "'%s': a map of %dx%d cells", name(), columns, rows);
    resizeCopy(columns, rows);
    copy_->madeEmpty = true;
    std::memset(copy_->cells, 0, size_t(columns * rows) * sizeof(uint16_t));
    idle_frames::requestFrame();
}

// --- Saving changes --------------------------------------------------------------------------

bool TileMapLayer::nextChangedCell(int &at, MapCell &cell, uint16_t &now) const
{
    if (!copy_ || !map_ || map_ == source_)
        return false; // nothing here changes
    const int width = map_->width();
    if (map_->streamed())
    {
        if (at >= copy_->overrides->count())
            return false;
        now = copy_->overrides->cellAt(at);
        const uint32_t place = copy_->overrides->placeAt(at++);
        const int chunk = int(place >> 10), index = int(place & 1023);
        cell = {(chunk % map_->chunkCols()) * map_chunks::SIZE + (index & (map_chunks::SIZE - 1)),
                (chunk / map_->chunkCols()) * map_chunks::SIZE + (index >> map_chunks::SHIFT)};
        return true;
    }
    for (const int cells = width * map_->height(); at < cells; at++)
    {
        const int x = at % width, y = at / width;
        if (copy_->cells[at] != (copy_->madeEmpty ? 0 : source_->cell(x, y)))
        {
            cell = {x, y};
            now = copy_->cells[at++];
            return true;
        }
    }
    return false;
}

bool TileMapLayer::storeChanges(AnyMapChanges &changes) const
{
    DL_ASSERT(map_, "'%s': storeChanges needs a map", name());
    DL_ASSERT(map_->width() * map_->height() <= 65536,
              "'%s': storeChanges: map '%s' has %dx%d cells, and a MapChanges can number 65536", name(), map_->name(),
              map_->width(), map_->height());
    MapCell cell;
    uint16_t now;
    int count = 0;
    if (map_->streamed() && map_ != source_)
        count = copy_->overrides->count();
    else
        for (int at = 0; nextChangedCell(at, cell, now);)
            count++;
    if (count > changes.capacity_)
        return false;
    changes.header_ = {core::hashName(map_->name()), uint16_t(map_->width()), uint16_t(map_->height()), uint32_t(count)};
    AnyMapChanges::Cell *to = changes.cells_;
    for (int at = 0; nextChangedCell(at, cell, now);)
        *to++ = {uint16_t(cell.y * map_->width() + cell.x), now};
    return true;
}

bool TileMapLayer::restoreChanges(const AnyMapChanges &changes)
{
    assertChangeable("restoreChanges");
    const AnyMapChanges::Header &from = changes.header_;
    if (from.map != core::hashName(map_->name()) || from.width != map_->width() || from.height != map_->height())
        return false;
    bool allWritten = true, changed = false;
    for (uint32_t i = 0; i < from.count; i++)
    {
        const AnyMapChanges::Cell &c = changes.cells_[i];
        const int x = c.index % from.width, y = c.index / from.width;
        // A tile the set no longer has, or a damaged save: the cell stays as made.
        if (y < from.height && tile_cell::tile(c.cell) < map_->tileSet().tileCount())
            allWritten = writeCell(x, y, c.cell, changed) && allWritten;
    }
    if (changed)
    {
        copy_->changes.everythingChanged();
        idle_frames::requestFrame();
    }
    return allWritten;
}
