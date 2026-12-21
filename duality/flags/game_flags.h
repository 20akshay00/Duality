// GameFlags<N>: what the game's flags (data/flags.json) hold now, as plain data with no heap: put it
// in a DL_SAVE struct and it saves with the rest of the game's progress.
//
//     struct Progress { GameFlags<32> flags; ItemBag<32> items; };
//     DL_SAVE(Progress, flags, items)
//
//     progress.flags.set(tables::flags::boss_beaten);        // 1
//     if (progress.flags.isSet(tables::flags::boss_beaten)) ...
//     progress.flags.add(tables::flags::smith_visits);       // a counter
//
// N is how many flags may differ from their start at once; the number of rows in data/flags.json
// is always enough. ink reads and writes the same flags once the game names them:
// DialogueRunner::useGameFlags(progress.flags).
//
// Saved: each flag that differs from its start as two 32-bit words, the hash of its id and its
// value. A save made with another N loads (what fits); a flag no longer in data/flags.json is dropped.

#pragma once

#include "duality/flags/any_game_flags.h"

#include <cstdint>

/// The game's flags (data/flags.json), at most `Capacity` of them away from their start; a member
/// of a DL_SAVE struct. What it can do is AnyGameFlags' (get, isSet, set, add, reset).
template <int Capacity>
class GameFlags : public AnyGameFlags
{
    static_assert(Capacity > 0 && Capacity <= 1024, "GameFlags: between 1 and 1024 flags");

public:
    GameFlags() : AnyGameFlags(storage_, Capacity) {}
    GameFlags(const GameFlags &other) : AnyGameFlags(storage_, Capacity) { copyFrom(other); }
    GameFlags &operator=(const GameFlags &other)
    {
        copyFrom(other);
        return *this;
    }

    // DL_SAVE's hook (save.h, SavesItself).
    static constexpr int dlSaveBytes = Capacity * 8;
    void dlSaveWrite(uint8_t *out) const { writeValues(out); }
    void dlSaveRead(const uint8_t *in, int size) { readValues(in, size); }

private:
    FlagValue storage_[Capacity] = {};
};
