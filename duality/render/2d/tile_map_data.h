// TileMapData: a grid of cells, each showing a tile of a TileSet (tile_set.h),
// perhaps flipped. Read-only (in ROM); made by the map converter from Tiled maps
// (13c), or in code (tests). What a TileMapLayer (nodes/2d/canvas/tile_map_layer.h)
// draws. Found by name, like textures: scene files name a map's layers
// ("level1/Ground"), the loader looks them up. docs/learning/tilemaps.html, section 4.

#pragma once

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
        return x >= 0 && y >= 0 && x < width_ && y < height_ ? cells_[y * width_ + x] : 0;
    }

private:
    const char *name_;
    uint32_t id_;
    const TileSet *tileSet_;
    int width_, height_;
    const uint16_t *cells_;
    TileMapData *next_ = nullptr;
};
