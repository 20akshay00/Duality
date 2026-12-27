#include "duality/render/2d/tile_map_data.h"

#include "duality/core/hash.h"
#include "duality/render/2d/map_chunk_cache.h"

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

TileMapData::TileMapData(const char *name, const TileSet &tileSet, int width, int height, uint32_t fileOffset,
                         uint8_t *slots)
    : name_(name), id_(core::hashName(name)), tileSet_(&tileSet), width_(width), height_(height), cells_(nullptr),
      fileOffset_(fileOffset), slots_(slots)
{
    next_ = tileMaps();
    tileMaps() = this;
}

TileMapData::TileMapData(const TileMapData &original, int width, int height, const uint16_t *cells,
                         const CellChanges &changes)
    : name_(original.name_), id_(original.id_), tileSet_(original.tileSet_), width_(width), height_(height),
      cells_(cells), changes_(&changes)
{
}

TileMapData::TileMapData(const TileMapData &original, uint8_t *slots, const CellOverrides &overrides,
                         const CellChanges &changes)
    : name_(original.name_), id_(original.id_), tileSet_(original.tileSet_), width_(original.width_),
      height_(original.height_), cells_(nullptr), fileOffset_(original.fileOffset_), slots_(slots), changes_(&changes),
      overrides_(&overrides)
{
}

TileMapData::~TileMapData()
{
    if (streamed())
        MapChunkCache::instance().forget(*this);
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

uint16_t TileMapData::streamedCell(int x, int y) const
{
    const int chunk = (y >> map_chunks::SHIFT) * chunkCols() + (x >> map_chunks::SHIFT);
    const int index = map_chunks::indexInChunk(x, y);
    // A changed cell is known without its chunk: a navigation grid follows a change far from the camera
    // without reading the card.
    if (overrides_ && !slots_[chunk])
        if (const uint16_t *changed = overrides_->find(CellOverrides::place(chunk, index)))
            return *changed;
    return MapChunkCache::instance().cells(*this, chunk)[index];
}
