// ItemBag<N>: how many of each item the player holds, in at most N stacks (one per kind), in the
// order they were first added. Plain data with no heap: put it in a DL_SAVE struct and it saves
// with the rest of the game's progress.
//
//     struct Progress { ItemBag<32> items; int coins = 0; };
//     DL_SAVE(Progress, items, coins)
//
//     progress.items.add("potion", 3);             // 3 (or fewer: the item's max, a full bag)
//     if (progress.items.has("old_key")) ...
//
// Saved: each stack as two 32-bit words, the hash of the item's id and the count. A save made with
// a smaller or larger N loads (what fits); an item no longer in data/items.json is dropped on load.

#pragma once

#include "duality/items/any_item_bag.h"

#include <cstdint>

/// How many of each item the player holds, in at most `Capacity` kinds; a member of a DL_SAVE struct.
/// What it can do is AnyItemBag's (add, remove, count, has, ...).
template <int Capacity>
class ItemBag : public AnyItemBag
{
    static_assert(Capacity > 0 && Capacity <= 1024, "ItemBag: between 1 and 1024 kinds");

public:
    ItemBag() : AnyItemBag(storage_, Capacity) {}
    ItemBag(const ItemBag &other) : AnyItemBag(storage_, Capacity) { copyFrom(other); }
    ItemBag &operator=(const ItemBag &other)
    {
        copyFrom(other);
        return *this;
    }

    // DL_SAVE's hook (save.h, SavesItself).
    static constexpr int dlSaveBytes = Capacity * 8;
    void dlSaveWrite(uint8_t *out) const { writeStacks(out); }
    void dlSaveRead(const uint8_t *in, int size) { readStacks(in, size); }

private:
    ItemStack storage_[Capacity] = {};
};
