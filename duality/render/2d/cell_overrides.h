// CellOverrides: the cells of a streamed map that the game changed. The card can't be written, so the
// MapChunkCache lays these over each chunk it reads (TileMapData::overrides), and a cell read from a loaded
// chunk costs the same as on a map that never changes.
//
// Sorted by chunk, then by place in the chunk: a chunk's own are found by a binary search and lie together,
// and adding them in that order never moves the ones already there. Its owner gives the memory, 6 bytes a cell.

#pragma once

#include <cstdint>
#include <cstring>

class CellOverrides
{
public:
    CellOverrides(uint32_t *places, uint16_t *cells, int capacity) : places_(places), cells_(cells), capacity_(capacity) {}

    int count() const { return count_; }
    int capacity() const { return capacity_; }
    void clear() { count_ = 0; }

    // Where a cell is: its chunk, and its index in the chunk's 32x32 cells.
    static constexpr uint32_t place(int chunk, int index) { return uint32_t(chunk) << 10 | uint32_t(index); }

    // Changes a cell. False if it isn't listed yet and the table is full.
    bool set(uint32_t place, uint16_t cell)
    {
        const int at = firstFrom(place);
        if (at == count_ || places_[at] != place)
        {
            if (count_ == capacity_)
                return false;
            std::memmove(places_ + at + 1, places_ + at, size_t(count_ - at) * sizeof(uint32_t));
            std::memmove(cells_ + at + 1, cells_ + at, size_t(count_ - at) * sizeof(uint16_t));
            places_[at] = place;
            count_++;
        }
        cells_[at] = cell;
        return true;
    }
    // The changed cell, or nullptr where the map is as it was made.
    const uint16_t *find(uint32_t place) const
    {
        const int at = firstFrom(place);
        return at < count_ && places_[at] == place ? cells_ + at : nullptr;
    }
    // Writes a chunk's changed cells over the ones read from the card.
    void applyTo(int chunk, uint16_t *chunkCells) const
    {
        for (int i = firstFrom(place(chunk, 0)); i < count_ && int(places_[i] >> 10) == chunk; i++)
            chunkCells[places_[i] & 1023] = cells_[i];
    }
    // The `i`th place in order, 0 to count() - 1.
    uint32_t placeAt(int i) const { return places_[i]; }
    uint16_t cellAt(int i) const { return cells_[i]; }

private:
    // The first entry at `place` or after it.
    int firstFrom(uint32_t place) const
    {
        int low = 0, high = count_;
        while (low < high)
        {
            const int middle = (low + high) / 2;
            if (places_[middle] < place)
                low = middle + 1;
            else
                high = middle;
        }
        return low;
    }

    uint32_t *places_;
    uint16_t *cells_;
    int capacity_;
    int count_ = 0;
};
