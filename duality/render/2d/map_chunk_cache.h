// MapChunkCache: the RAM that holds pieces of large maps read from the ROM's files
// (docs/game-features-plan.md, F8b).
//
// A map layer wider or taller than 64 cells isn't compiled into the program: the build writes it
// to the ROM file `maps/chunks.bin` in chunks of 32x32 cells (2 KB, edge chunks padded), and a
// TileMapData (tile_map_data.h) reads its cells through this cache. There is one cache for every
// streamed layer, DL_MAP_CHUNKS slots of 2 KB. The generated maps.cpp has their memory and hands it over
// with a MapChunkMemory, only when the game has a streamed layer.
//
// Two ways in:
//   - `prefetch`: the renderer asks for the chunks under a layer's window and a margin around it
//     before it fills the window, so a scrolling camera finds its chunks loaded. Loads in the
//     margin are limited per frame (PREFETCH_PER_FRAME); those under the window always load.
//   - `cells`: a read through TileMapData::cell. A chunk not loaded is read at once: a stall,
//     counted for the resource monitor (collision or code far from the camera).
// The cells a game changed (cell_overrides.h) are written over each chunk as it loads, and into a loaded one
// by `overwrite`.
// When the cache is full the chunk used longest ago is dropped, and its map forgets it.
//
// Not thread-safe; everything runs in the main loop.

#pragma once

#include "duality/core/memory/engine_limits.h"

#include <cstdint>

class TileMapData;

namespace map_chunks {

constexpr int SIZE = 32;                       // cells per side of a chunk
constexpr int SHIFT = 5;                       // log2(SIZE)
constexpr int CELLS = SIZE * SIZE;             // cells per chunk
constexpr int BYTES = CELLS * 2;               // bytes per chunk, in the file and in RAM
constexpr const char *FILE = "maps/chunks.bin"; // the ROM file of every streamed layer
constexpr int PREFETCH_PER_FRAME = 2;          // margin chunks read per frame at most

// Where a map's cell (x, y) is in its chunk's cells.
constexpr int indexInChunk(int x, int y) { return (y & (SIZE - 1)) << SHIFT | (x & (SIZE - 1)); }

// Reads `bytes` at `offset` of the chunk file into `to`; false if it can't. The default reads the
// ROM's files (platform::readRomFile); tests set their own.
using Reader = bool (*)(uint32_t offset, void *to, int bytes);

struct Stats
{
    uint32_t loads = 0;  // chunks read since the start, prefetched or not
    uint32_t stalls = 0; // of those, read because a cell was asked for before it was prefetched
    int used = 0;        // slots holding a chunk now
};

} // namespace map_chunks

// The cache's memory: DL_MAP_CHUNKS chunks (a global).
struct MapChunkMemory
{
    explicit MapChunkMemory(uint16_t (*chunks)[map_chunks::CELLS]);
};

class MapChunkCache
{
public:
    static MapChunkCache &instance();

    // The cells of chunk `chunk` of `map` (row by row, 32x32), read now if not loaded (a stall).
    const uint16_t *cells(const TileMapData &map, int chunk);
    // Loads the chunks of `map` covering cells [col0, col1) x [row0, row1) (clamped to the map),
    // those inside [inner...) always, the rest only while this frame's prefetch budget lasts.
    void prefetch(const TileMapData &map, int col0, int row0, int col1, int row1, int innerCol0, int innerRow0,
                  int innerCol1, int innerRow1);
    // Writes a changed cell into chunk `chunk` of `map` if it is loaded; if not, loading it will.
    void overwrite(const TileMapData &map, int chunk, int index, uint16_t cell);
    // A new frame: the prefetch budget is refilled, and chunks used from now on count as newer.
    void newFrame();
    // Drops every chunk of `map` (when its data goes away: tests, the editor's reloads).
    void forget(const TileMapData &map);
    // Drops everything (tests).
    void clear();

    void setReader(map_chunks::Reader reader) { reader_ = reader; }
    const map_chunks::Stats &stats() const { return stats_; }
    static constexpr int capacity() { return DL_MAP_CHUNKS; }

private:
    struct Slot
    {
        const TileMapData *map = nullptr; // nullptr: free
        int chunk = 0;
        uint32_t lastUse = 0; // the frame it was last read
    };

    friend struct MapChunkMemory;
    const uint16_t *load(const TileMapData &map, int chunk);
    int freeSlot();

    Slot slots_[DL_MAP_CHUNKS];
    uint16_t (*cells_)[map_chunks::CELLS] = nullptr; // the MapChunkMemory's
    map_chunks::Reader reader_;
    map_chunks::Stats stats_;
    uint32_t frame_ = 1;
    int budget_ = map_chunks::PREFETCH_PER_FRAME;

    MapChunkCache();
};
