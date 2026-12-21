// The game's flags, from its data/flags.json (docs/game-features-plan.md, F15): progress the game
// reads later ("boss beaten", "times talked to the smith"), named once and saved by name hash. The
// table is fixed at build time: the generated tables.cpp registers it at start-up. What each flag
// holds now is a GameFlags' (game_flags.h), a member of the game's save data.

#pragma once

#include "duality/core/hash.h"

#include <cstdint>

/// One flag, as data/flags.json names it. Read only: the table is fixed at build time.
struct FlagDef
{
    /// The name code and ink use ("boss_beaten"): letters, digits and '_'.
    const char *id;
    /// The hash of `id`; saves store this, so data/flags.json may be reordered without breaking them.
    uint32_t hash;
    /// The value before the game sets it: the row's `start` cell (0, or 1 for a bool `true`).
    int32_t start;
};

namespace flags {

/// The flag with this id, or nullptr if data/flags.json has none.
const FlagDef *find(const char *id);
/// The flag whose id hashes to `hash`, or nullptr.
const FlagDef *find(uint32_t hash);
/// How many flags data/flags.json lists.
int count();
/// The `index`th flag in data/flags.json's order (0 to count() - 1).
const FlagDef &at(int index);

// Sets the table (the generated tables.cpp does it at start-up; tests and the editor set their own).
void setTable(const FlagDef *table, int count);

struct TableRegistration
{
    TableRegistration(const FlagDef *table, int count) { setTable(table, count); }
};

} // namespace flags
