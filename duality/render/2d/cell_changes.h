// CellChanges: which cells of a map changed lately, for whoever keeps something made from them (the
// renderer's window, the navigation grid) to update that part alone.
//
// Every change takes the next number of one count shared by all maps. A reader keeps the number of the
// last change it has seen and asks for those after it. Only the newest CAPACITY are kept: a reader
// further behind is told so, and rereads the whole map. The count is shared so that a new map at a dead
// one's address (the next scene's layer) is never taken for the old one: its numbers are all newer.

#pragma once

#include <cstdint>

// A rectangle of a map's cells.
struct MapCellRect
{
    int col = 0, row = 0, cols = 0, rows = 0;
};

class CellChanges
{
public:
    static constexpr int CAPACITY = 32;

    CellChanges() { everythingChanged(); }

    void add(const MapCellRect &cells)
    {
        Change &slot = changes_[count_ % CAPACITY];
        if (count_ >= CAPACITY)
            forgotten_ = slot.number;
        slot = {cells, latest_ = ++lastNumber()};
        count_++;
    }
    // Other cells altogether: every reader rereads the map.
    void everythingChanged()
    {
        count_ = 0;
        forgotten_ = latest_ = ++lastNumber();
    }

    // The newest change's number: what a reader that is up to date keeps.
    uint32_t latest() const { return latest_; }
    // Whether every change after number `seen` is still here. False: reread the whole map.
    bool knownSince(uint32_t seen) const { return seen >= forgotten_; }
    // Calls f(const MapCellRect &) for each change after number `seen`, oldest first.
    template <class F>
    void forEachSince(uint32_t seen, F f) const
    {
        for (uint32_t i = count_ > CAPACITY ? count_ - CAPACITY : 0; i < count_; i++)
            if (changes_[i % CAPACITY].number > seen)
                f(changes_[i % CAPACITY].cells);
    }

private:
    struct Change
    {
        MapCellRect cells;
        uint32_t number = 0;
    };
    static uint32_t &lastNumber()
    {
        static uint32_t number = 0;
        return number;
    }

    Change changes_[CAPACITY];
    uint32_t count_ = 0;     // changes added since everythingChanged()
    uint32_t forgotten_ = 0; // the newest change no longer listed
    uint32_t latest_ = 0;
};
