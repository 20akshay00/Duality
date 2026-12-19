// The game's item kinds, from its items.json (the build turns the file into a generated .cpp that
// registers the table at start-up). Rules on top of items (slots, weight, equipment, shops) are
// the game's: `tags` and `data` are where it keeps what they need. Plan: docs/game-features-plan.md, F10.

#pragma once

#include "duality/core/hash.h"

#include <cstdint>

/// A named whole number on an item (items.json's "data"): a price, a heal amount, a damage.
struct ItemValue
{
    const char *key;
    int32_t value;
};

/// One kind of item, as items.json describes it. Read only: the table is fixed at build time.
struct ItemDef
{
    /// The name code and ink use ("potion"): letters, digits and '_'.
    const char *id;
    /// The hash of `id`; saves store this, so items.json may be reordered without breaking them.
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
    const ItemValue *values;
    int valueCount;

    /// True if items.json gives this item the tag (`"tags": ["key", "quest"]`).
    bool hasTag(const char *tag) const;
    /// A named number from items.json's "data" (`value("price")`); `fallback` if it has none.
    int32_t value(const char *key, int32_t fallback = 0) const;
};

namespace items {

/// The item with this id, or nullptr if items.json has none.
const ItemDef *find(const char *id);
/// The item whose id hashes to `hash`, or nullptr.
const ItemDef *find(uint32_t hash);
/// How many kinds of item items.json lists.
int kindCount();
/// The `index`th item in items.json's order (0 to kindCount() - 1).
const ItemDef &kindAt(int index);

// Sets the table (the generated items.cpp does it at start-up; tests set their own).
void setTable(const ItemDef *table, int count);

struct TableRegistration
{
    TableRegistration(const ItemDef *table, int count) { setTable(table, count); }
};

} // namespace items
