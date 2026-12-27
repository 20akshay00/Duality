// TileMapData: a grid of cells, each showing a tile of a TileSet (tile_set.h),
// perhaps flipped. Read-only (in ROM); made by the map converter from Tiled maps
// (13c), or in code (tests). A layer whose cells change (TileMapLayer::changeableCells) shows a TileMapData
// of its own over cells in RAM, which lists what changed (cell_changes.h). What a TileMapLayer (nodes/2d/canvas/tile_map_layer.h)
// draws. A layer wider or taller than 64 cells is streamed (F8b): its cells stay in the ROM's
// files and come in by chunks through the MapChunkCache (map_chunk_cache.h). Found by name, like textures: scene files name a map's layers
// ("level1/Ground"), the loader looks them up. docs/learning/tilemaps.html, section 4.

#pragma once

#include "duality/render/2d/cell_changes.h"
#include "duality/render/2d/cell_overrides.h"
#include "duality/render/2d/tile_set.h"

#include <cstdint>

// A cell of a TileMapData: 0 is empty; otherwise the tile's number + 1 in bits 0-13,
// and the flips.
namespace tile_cell {
constexpr uint16_t FLIP_X = 1u << 14, FLIP_Y = 1u << 15, TILE_MASK = 0x3FFF;
constexpr uint16_t make(int tile, bool flipX = false, bool flipY = false)
{
    return uint16_t((tile + 1) | (flipX ? FLIP_X : 0) | (flipY ? FLIP_Y : 0));
}
constexpr int tile(uint16_t cell) { return int(cell & TILE_MASK) - 1; } // -1: empty
} // namespace tile_cell

class TileMapData
{
public:
    // `cells`: width x height of tile_cell values, row by row; must outlive this.
    TileMapData(const char *name, const TileSet &tileSet, int width, int height, const uint16_t *cells);
    // A streamed map: its chunks start at `fileOffset` in map_chunks::FILE, row of chunks by row,
    // each 32x32 cells. `slots`: one zeroed byte per chunk, the cache's to write; must outlive this.
    TileMapData(const char *name, const TileSet &tileSet, int width, int height, uint32_t fileOffset,
                uint8_t *slots);
    // A changeable copy's view of `cells`, which its owner writes, telling `changes`. It has `original`'s
    // name and tile set but isn't found by name. Both must outlive this.
    TileMapData(const TileMapData &original, int width, int height, const uint16_t *cells, const CellChanges &changes);
    // A changeable copy of `original`, a streamed map: the same chunks of the file with `overrides` laid over
    // them. It has `slots` of its own, since its loaded chunks hold other cells. All must outlive this.
    TileMapData(const TileMapData &original, uint8_t *slots, const CellOverrides &overrides, const CellChanges &changes);
    TileMapData(const TileMapData &) = delete;
    TileMapData &operator=(const TileMapData &) = delete;
    ~TileMapData();

    static const TileMapData *find(uint32_t id);
    static const TileMapData *find(const char *name);

    const char *name() const { return name_; }
    const TileSet &tileSet() const { return *tileSet_; }
    int width() const { return width_; }   // in tiles
    int height() const { return height_; }
    uint16_t cell(int x, int y) const // 0 (empty) outside the map
    {
        if (x < 0 || y < 0 || x >= width_ || y >= height_)
            return 0;
        return cells_ ? cells_[y * width_ + x] : streamedCell(x, y);
    }

    // What changed lately; nullptr for a map whose cells never change.
    const CellChanges *changes() const { return changes_; }

    // Streamed maps (the MapChunkCache's side).
    bool streamed() const { return cells_ == nullptr; }
    int chunkCols() const { return (width_ + 31) >> 5; }
    int chunkRows() const { return (height_ + 31) >> 5; }
    uint32_t fileOffset() const { return fileOffset_; }
    // Can cell (x, y), inside the map, be read without reading the card?
    bool cellLoaded(int x, int y) const { return cells_ || slots_[(y >> 5) * chunkCols() + (x >> 5)]; }
    // The cells the game changed; nullptr for a map read as it was made.
    const CellOverrides *overrides() const { return overrides_; }
    // The cache slot + 1 holding a chunk, 0 if none.
    uint8_t &slotOf(int chunk) const { return slots_[chunk]; }

private:
    uint16_t streamedCell(int x, int y) const;

    const char *name_;
    uint32_t id_;
    const TileSet *tileSet_;
    int width_, height_;
    const uint16_t *cells_;   // nullptr: streamed
    uint32_t fileOffset_ = 0; // streamed: where its chunks start in the file
    uint8_t *slots_ = nullptr; // streamed: per chunk, the cache slot + 1
    const CellChanges *changes_ = nullptr;
    const CellOverrides *overrides_ = nullptr;
    TileMapData *next_ = nullptr;
};
