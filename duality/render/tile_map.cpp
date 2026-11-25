#include "duality/render/tile_map.h"

#include "duality/core/assert.h"
#include "duality/core/hash.h"

namespace {

// The lists of everything constructed, by name (globals, like textures). Each is a
// function-local static, valid before any static constructor uses it.
TileSet *&tileSets()
{
    static TileSet *first = nullptr;
    return first;
}
TileMapData *&tileMaps()
{
    static TileMapData *first = nullptr;
    return first;
}

} // namespace

// --- TileSet -------------------------------------------------------------------------------

TileSet::TileSet(const char *name, Texture &image, int tileSize, int columns, int tileCount)
    : name_(name), id_(core::hashName(name)), image_(&image), tileSize_(tileSize), columns_(columns),
      tileCount_(tileCount)
{
    DL_ASSERT(tileSize == 8 || tileSize == 16 || tileSize == 32, "tile set '%s': tiles of %d px (8, 16 or 32)", name,
              tileSize);
    next_ = tileSets();
    tileSets() = this;
}

TileSet::~TileSet()
{
    for (TileSet **p = &tileSets(); *p; p = &(*p)->next_)
        if (*p == this)
        {
            *p = next_;
            return;
        }
}

const TileSet *TileSet::find(uint32_t id)
{
    for (const TileSet *t = tileSets(); t; t = t->next_)
        if (t->id_ == id)
            return t;
    return nullptr;
}

const TileSet *TileSet::find(const char *name) { return find(core::hashName(name)); }

uint16_t TileSet::cell(int tile, int cx, int cy) const
{
    const int k = cellsPerTile();
    const int col = (tile % columns_) * k + cx, row = (tile / columns_) * k + cy;
    const int cellsWide = (image_->width() + 7) / 8;
    return image_->data()->map[row * cellsWide + col];
}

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
