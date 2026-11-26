// Tile sets and tile map data (docs/tilemaps.html, section 4): what a
// TileMapLayer (nodes/2d/tile_map_layer.h) draws.
//
//   TileSet      an image of square tiles (8, 16 or 32 pixels), as a background
//                texture (its distinct 8x8 hardware tiles once each, and a map of
//                cells); a tile is a block of cells in that map.
//   TileMapData  a grid of cells: which tile of a tile set each one shows, and
//                whether it is flipped. Read-only (in ROM); made by the map
//                converter from Tiled maps (13c), or in code (tests).
//
// A tile set may also have (from Tiled's tile set editor):
//   animations   a tile shows other tiles in turn, each for some frames. Every
//                cell with that tile animates; the renderer swaps the tile a
//                cell shows (TileSet::shownTile), the graphics stay as they are.
//   custom data  named values per tile ("damage", "solid", "kind"), read through
//                TileData (Godot's TileData.get_custom_data).
//   collision    shapes per tile (Tiled's tile collision editor): convex polygons
//                grown by a radius, some one-way; a TileMapLayer's tiles block
//                bodies with them (13d; nodes/tree/physics_server.h).
//
// Both are found by name, like textures: scene files name a map's layers
// ("level1/ground"), the loader looks them up.

#pragma once

#include "duality/core/math/fixed.h"
#include "duality/render/texture.h"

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

// One frame of a tile's animation: the tile shown, and for how long (in 1/60 s ticks).
struct TileAnimationFrame
{
    uint16_t tile;
    uint16_t duration;
};

// A tile's animation: its frames in turn; `period` (their durations' sum) ticks per loop.
struct TileAnimation
{
    uint16_t tile;
    uint16_t frameCount;
    uint32_t period;
    const TileAnimationFrame *frames;
};

// A custom data layer (Godot's term): one property's values for every tile of a set;
// tiles without one have 0 / false / "".
enum class CustomDataType : uint8_t
{
    Int,
    Bool,
    Fx12,   // raw, in `values`
    String, // in `strings`
};
struct TileCustomDataLayer
{
    const char *name;
    uint32_t id; // core::hashName(name)
    CustomDataType type;
    const int32_t *values;       // tileCount entries (Int, Bool, Fx12)
    const char *const *strings;  // tileCount entries (String)
};

// One collision shape of a tile, in 1/16 px from the tile's top-left corner: a convex
// polygon of 1 to 8 points in the positive sense (core/math/sweep.h) grown by
// `radius` (a rectangle: 4 points; a circle: 1 point and its radius).
struct TileCollisionShape
{
    static constexpr int UNIT = 16; // points per pixel
    uint8_t pointCount;
    bool oneWay;     // blocks only from above (from below, for a tile flipped in y)
    bool box;        // an axis-aligned rectangle (points 0 and 2 are opposite corners): the fast path
    uint16_t radius; // 1/16 px
    int16_t points[8][2];
};

// A tile set's optional per-tile tables (each may be empty; all must outlive it).
struct TileSetTables
{
    const TileAnimation *animations = nullptr;
    int animationCount = 0;
    const TileCustomDataLayer *customData = nullptr;
    int customDataCount = 0;
    const TileCollisionShape *shapes = nullptr; // every tile's, tile by tile
    const uint16_t *firstShape = nullptr;       // tileCount + 1 entries: tile t's are [firstShape[t], firstShape[t + 1])
};

class TileSet
{
public:
    // `image` is a background texture `columns` tiles wide; tiles are numbered
    // row by row from its top-left corner.
    TileSet(const char *name, Texture &image, int tileSize, int columns, int tileCount,
            const TileSetTables &tables = {});
    TileSet(const TileSet &) = delete;
    TileSet &operator=(const TileSet &) = delete;
    ~TileSet();

    static const TileSet *find(uint32_t id);
    static const TileSet *find(const char *name);

    const char *name() const { return name_; }
    Texture &image() const { return *image_; }
    int tileSize() const { return tileSize_; }
    int cellsPerTile() const { return tileSize_ / 8; } // along each side
    int columns() const { return columns_; }
    int tileCount() const { return tileCount_; }

    // The image's map entry (texture.h: tile number 1-based, flips) for cell
    // (cx, cy) of `tile`, 0 <= cx, cy < cellsPerTile().
    uint16_t cell(int tile, int cx, int cy) const;

    // Animations, against a clock that counts ticks (1/60 s; the renderer's): the tile a
    // cell with `tile` shows at `clock`, and the tick at which any animated tile last
    // changed (the renderer rebuilds a layer when this does; 0 without animations).
    bool animated() const { return tables_.animationCount > 0; }
    int animationCount() const { return tables_.animationCount; }
    const TileAnimation &animation(int i) const { return tables_.animations[i]; }
    int shownTile(int tile, uint32_t clock) const;
    uint32_t lastAnimationChange(uint32_t clock) const;

    // Custom data layers: by name (nullptr if there is none).
    const TileCustomDataLayer *customData(uint32_t id) const;
    int customDataCount() const { return tables_.customDataCount; }
    const TileCustomDataLayer &customDataAt(int i) const { return tables_.customData[i]; }

    // Collision shapes: does any tile have one, and a tile's (how many; `first` is set).
    bool hasCollision() const { return tables_.shapes != nullptr; }
    int collisionShapes(int tile, const TileCollisionShape *&first) const;

private:
    const char *name_;
    uint32_t id_;
    Texture *image_;
    int tileSize_, columns_, tileCount_;
    TileSetTables tables_;
    TileSet *next_ = nullptr;
};

// One tile of a tile set, to read its custom data (Godot's TileData):
//
//     TileData d = ground->cellTileData(ground->worldToMap(position));
//     if (d.customBool("hurts")) health -= d.customInt("damage");
//
// Asking for a layer the tile set doesn't have, or with the wrong type, panics
// (naming the tile set and the layer): a misspelt name would otherwise read 0.
// An empty cell gives an invalid TileData, whose values are 0 / false / "".
class TileData
{
public:
    TileData() = default;
    TileData(const TileSet *tileSet, int tile) : tileSet_(tileSet), tile_(tile) {}

    bool valid() const { return tileSet_ && tile_ >= 0; }
    const TileSet *tileSet() const { return tileSet_; }
    int tile() const { return tile_; }

    bool hasCustomData(const char *name) const;
    int customInt(const char *name) const;
    bool customBool(const char *name) const;
    fx12 customFx12(const char *name) const;
    const char *customString(const char *name) const;

private:
    int32_t value(const char *name, CustomDataType type) const;

    const TileSet *tileSet_ = nullptr;
    int tile_ = -1;
};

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
