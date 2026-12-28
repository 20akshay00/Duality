#include "duality/render/2d/map_chunk_cache.h"

#include "duality/core/assert.h"
#include "duality/platform/platform.h"
#include "duality/render/2d/tile_map_data.h"

#include <cstring>

namespace {

// The chunk file stays open from the first read on: one of the ROM_FILES handles.
bool readRom(uint32_t offset, void *to, int bytes)
{
    static int file = -1;
    if (file < 0)
        file = platform::openRomFile(map_chunks::FILE);
    return file >= 0 && platform::seekRomFile(file, offset) && platform::readRomFile(file, to, bytes) == bytes;
}

} // namespace

MapChunkMemory::MapChunkMemory(uint16_t (*chunks)[map_chunks::CELLS]) { MapChunkCache::instance().cells_ = chunks; }

MapChunkCache &MapChunkCache::instance()
{
    static MapChunkCache cache;
    return cache;
}

MapChunkCache::MapChunkCache() : reader_(readRom) {}

const uint16_t *MapChunkCache::cells(const TileMapData &map, int chunk)
{
    const uint8_t slot = map.slotOf(chunk);
    if (slot)
    {
        slots_[slot - 1].lastUse = frame_;
        return cells_[slot - 1];
    }
    stats_.stalls++;
    return load(map, chunk);
}

void MapChunkCache::prefetch(const TileMapData &map, int col0, int row0, int col1, int row1, int innerCol0,
                             int innerRow0, int innerCol1, int innerRow1)
{
    using map_chunks::SHIFT;
    auto chunkRange = [&](int c0, int r0, int c1, int r1, int out[4]) {
        out[0] = (c0 < 0 ? 0 : c0) >> SHIFT;
        out[1] = (r0 < 0 ? 0 : r0) >> SHIFT;
        out[2] = ((c1 > map.width() ? map.width() : c1) - 1) >> SHIFT;
        out[3] = ((r1 > map.height() ? map.height() : r1) - 1) >> SHIFT;
    };
    int inner[4], outer[4];
    chunkRange(innerCol0, innerRow0, innerCol1, innerRow1, inner);
    chunkRange(col0, row0, col1, row1, outer);
    // The window's own chunks first, whatever the budget: the refill reads them next.
    for (int cy = inner[1]; cy <= inner[3]; cy++)
        for (int cx = inner[0]; cx <= inner[2]; cx++)
        {
            const int chunk = cy * map.chunkCols() + cx;
            if (map.slotOf(chunk))
                slots_[map.slotOf(chunk) - 1].lastUse = frame_;
            else
                load(map, chunk);
        }
    for (int cy = outer[1]; cy <= outer[3]; cy++)
        for (int cx = outer[0]; cx <= outer[2]; cx++)
        {
            const int chunk = cy * map.chunkCols() + cx;
            if (map.slotOf(chunk))
                slots_[map.slotOf(chunk) - 1].lastUse = frame_;
            else if (budget_ > 0)
            {
                budget_--;
                load(map, chunk);
            }
        }
}

void MapChunkCache::overwrite(const TileMapData &map, int chunk, int index, uint16_t cell)
{
    if (const uint8_t slot = map.slotOf(chunk))
        cells_[slot - 1][index] = cell;
}

void MapChunkCache::newFrame()
{
    frame_++;
    budget_ = map_chunks::PREFETCH_PER_FRAME;
}

void MapChunkCache::forget(const TileMapData &map)
{
    for (int i = 0; i < DL_MAP_CHUNKS; i++)
        if (slots_[i].map == &map)
        {
            map.slotOf(slots_[i].chunk) = 0;
            slots_[i].map = nullptr;
            stats_.used--;
        }
}

void MapChunkCache::clear()
{
    for (int i = 0; i < DL_MAP_CHUNKS; i++)
        if (slots_[i].map)
        {
            slots_[i].map->slotOf(slots_[i].chunk) = 0;
            slots_[i].map = nullptr;
        }
    stats_ = {};
}

// A free slot, else the one used longest ago, emptied (its map forgets it).
int MapChunkCache::freeSlot()
{
    int oldest = 0;
    for (int i = 0; i < DL_MAP_CHUNKS; i++)
    {
        if (!slots_[i].map)
            return i;
        if (slots_[i].lastUse < slots_[oldest].lastUse)
            oldest = i;
    }
    Slot &s = slots_[oldest];
    s.map->slotOf(s.chunk) = 0;
    s.map = nullptr;
    stats_.used--;
    return oldest;
}

const uint16_t *MapChunkCache::load(const TileMapData &map, int chunk)
{
    DL_ASSERT(cells_, "Map '%s': no MapChunkMemory (the generated maps.cpp has it when a layer is streamed)", map.name());
    const int i = freeSlot();
    if (!reader_(map.fileOffset() + uint32_t(chunk) * map_chunks::BYTES, cells_[i], map_chunks::BYTES))
        DL_PANIC("Map '%s': can't read its chunk %d from %s in the ROM's files", map.name(), chunk, map_chunks::FILE);
    if (const CellOverrides *overrides = map.overrides())
        overrides->applyTo(chunk, cells_[i]);
    slots_[i] = {&map, chunk, frame_};
    map.slotOf(chunk) = uint8_t(i + 1);
    stats_.loads++;
    stats_.used++;
    return cells_[i];
}
