// The game's item kinds, from its items table (data/items.json; the build's tables run registers them
// at start-up, beside the table's typed rows in tables.h). Rules on top of items (slots, weight,
// equipment, shops) are the game's: the table's own columns and `tags` are where it keeps what they
// need. Plan: docs/game-features-plan.md, F10 and F14.

#pragma once

#include "duality/core/hash.h"

#include <cstdint>

/// One kind of item, as data/items.json describes it (its name, description, icon, max and tags
/// columns). Read only: the table is fixed at build time.
struct ItemDef
{
    /// The name code and ink use ("potion"): letters, digits and '_'.
    const char *id;
    /// The hash of `id`; saves store this, so the table may be reordered without breaking them.
    uint32_t hash;
    /// The name shown to the player ("Potion").
    const char *name;
    /// The longer text shown to the player ("" if none).
    const char *description;
    /// A frame number in the game's icon sheet (a Sprite2D's `frame`); 0 if none given.
    int icon;
    /// The most one bag holds; 0: no limit.
    int32_t max;
    const char *const *tags;
    int tagCount;

    /// True if the table gives this item the tag (`"tags": ["key", "quest"]`).
    bool hasTag(const char *tag) const;
};

namespace items {

/// The item with this id, or nullptr if the items table has none.
const ItemDef *find(const char *id);
/// The item whose id hashes to `hash`, or nullptr.
const ItemDef *find(uint32_t hash);
/// How many kinds of item the items table lists.
int kindCount();
/// The `index`th item in the table's order (0 to kindCount() - 1).
const ItemDef &kindAt(int index);

// Sets the table (the generated tables.cpp does it at start-up; tests set their own).
void setTable(const ItemDef *table, int count);

struct TableRegistration
{
    TableRegistration(const ItemDef *table, int count) { setTable(table, count); }
};

} // namespace items
