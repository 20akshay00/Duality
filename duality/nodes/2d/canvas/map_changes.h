// MapChanges<N>: the cells of a map that the game changed, in a form a DL_SAVE struct can hold. Plain data
// with no heap: 4 bytes a cell and 12 for the map's name and size, so 256 cells take a quarter of the default
// save file.
//
//     struct Progress { MapChanges<256> mine; };
//     DL_SAVE(Progress, mine)
//
//     ground->restoreChanges(progress.mine);       // in ready(), after save::load
//     ground->storeChanges(progress.mine);         // before save::store

#pragma once

#include "duality/nodes/2d/canvas/any_map_changes.h"

/// The changed cells of one map, at most `Capacity` of them; a member of a DL_SAVE struct.
///
/// `TileMapLayer::storeChanges()` fills it and `restoreChanges()` puts the cells back. It takes 4 bytes a cell of
/// the save file, which holds 4096 bytes unless Project Settings > Engine limits says otherwise. Keep one
/// for each map whose changes should last.
template <int Capacity>
class MapChanges : public AnyMapChanges
{
    static_assert(Capacity > 0 && Capacity <= 16000, "MapChanges: between 1 and 16000 cells");

public:
    MapChanges() : AnyMapChanges(storage_, Capacity) {}
    MapChanges(const MapChanges &other) : AnyMapChanges(storage_, Capacity) { copyFrom(other); }
    MapChanges &operator=(const MapChanges &other)
    {
        copyFrom(other);
        return *this;
    }

    // DL_SAVE's hook (save.h, SavesItself).
    static constexpr int dlSaveBytes = int(sizeof(Header)) + Capacity * int(sizeof(Cell));
    void dlSaveWrite(uint8_t *out) const { write(out); }
    void dlSaveRead(const uint8_t *in, int size) { read(in, size); }

private:
    Cell storage_[Capacity] = {};
};
