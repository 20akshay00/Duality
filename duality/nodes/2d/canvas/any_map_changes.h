// AnyMapChanges: a MapChanges (map_changes.h) of any capacity, for code that can't be a template on it:
// TileMapLayer::storeChanges and restoreChanges.

#pragma once

#include <cstdint>

/// Saved map changes of any capacity: what `MapChanges<N>` can do.
class AnyMapChanges
{
public:
    AnyMapChanges(const AnyMapChanges &) = delete; // MapChanges copies its own cells
    AnyMapChanges &operator=(const AnyMapChanges &) = delete;

    /// How many changed cells it holds.
    int count() const { return int(header_.count); }
    /// The most it can hold.
    int capacity() const { return capacity_; }
    /// Forgets them all, for a new game.
    void clear() { header_ = {}; }

protected:
    // Both as the save holds them, little-endian.
    struct Cell
    {
        uint16_t index; // row * the map's width + column
        uint16_t cell;  // a tile_cell value
    };
    struct Header
    {
        uint32_t map = 0; // its name's hash; 0: nothing stored yet
        uint16_t width = 0, height = 0; // 256x256 at most, so 16 bits hold a cell's index
        uint32_t count = 0;
    };
    static_assert(sizeof(Cell) == 4 && sizeof(Header) == 12);

    AnyMapChanges(Cell *cells, int capacity) : cells_(cells), capacity_(capacity) {}
    ~AnyMapChanges() = default;
    void copyFrom(const AnyMapChanges &other); // the cells that fit
    void write(uint8_t *out) const;            // the header, then every cell, the unused ones zero
    void read(const uint8_t *in, int size);

private:
    friend class TileMapLayer;

    Cell *cells_; // MapChanges' array
    int capacity_;
    Header header_;
};
