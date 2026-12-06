#include "duality/render/2d/tile_map_data.h"

#include "duality/core/hash.h"

namespace {

// Every TileMapData constructed, by name (as tile_set.cpp's list).
TileMapData *&tileMaps()
{
    static TileMapData *first = nullptr;
    return first;
}

} // namespace

// --- TileMapData ---------------------------------------------------------------------------

TileMapData::TileMapData(const char *name, const TileSet &tileSet, int width, int height, const uint16_t *cells)
    : name_(name), id_(core::hashName(name)), tileSet_(&tileSet), width_(width), height_(height), cells_(cells)
{
    next_ = tileMaps();
    tileMaps() = this;
}

TileMapData::~TileMapData()
{
    for (TileMapData **p = &tileMaps(); *p; p = &(*p)->next_)
        if (*p == this)
        {
            *p = next_;
            return;
        }
}

const TileMapData *TileMapData::find(uint32_t id)
{
    for (const TileMapData *m = tileMaps(); m; m = m->next_)
        if (m->id_ == id)
            return m;
    return nullptr;
}

const TileMapData *TileMapData::find(const char *name) { return find(core::hashName(name)); }
