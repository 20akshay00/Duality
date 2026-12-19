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
// a smaller or larger N loads (what fits); an item no longer in items.json is dropped on load.

#pragma once

#include "duality/items/item_table.h"

#include <cstdint>

/// One kind of item in a bag and how many of it.
struct ItemStack
{
    uint32_t item;  // ItemDef::hash
    int32_t count;  // at least 1 while the stack is in a bag
};

namespace items {

// The bag's operations, over its array (one copy of the code for every N).
int addTo(ItemStack *stacks, int &used, int capacity, uint32_t item, int count);
int removeFrom(ItemStack *stacks, int &used, uint32_t item, int count);
int countIn(const ItemStack *stacks, int used, uint32_t item);
void writeStacks(const ItemStack *stacks, int used, int capacity, uint8_t *out);
int readStacks(ItemStack *stacks, int capacity, const uint8_t *in, int size);
uint32_t hashOf(const char *id); // panics if items.json has no such item

} // namespace items

/// How many of each item the player holds, in at most `Capacity` kinds; a member of a DL_SAVE struct.
template <int Capacity>
class ItemBag
{
    static_assert(Capacity > 0 && Capacity <= 1024, "ItemBag: between 1 and 1024 kinds");

public:
    /// Adds up to `count` of the item; returns how many went in (fewer if the item's max is
    /// reached or the bag has no room for another kind). Panics on an id items.json doesn't list.
    int add(const char *id, int count = 1) { return add(items::hashOf(id), count); }
    int add(uint32_t item, int count = 1) { return changed(items::addTo(stacks_, used_, Capacity, item, count)); }
    /// Takes up to `count` of the item away; returns how many were taken.
    int remove(const char *id, int count = 1) { return remove(items::hashOf(id), count); }
    int remove(uint32_t item, int count = 1) { return changed(items::removeFrom(stacks_, used_, item, count)); }
    /// How many of the item the bag holds (0 if none).
    int count(const char *id) const { return items::countIn(stacks_, used_, items::hashOf(id)); }
    int count(uint32_t item) const { return items::countIn(stacks_, used_, item); }
    /// True if the bag holds at least `count` of the item.
    bool has(const char *id, int count = 1) const { return this->count(id) >= count; }
    /// Empties the bag.
    void clear()
    {
        changes_ += used_ > 0;
        used_ = 0;
    }

    /// How many kinds of item the bag holds (its stacks), in the order first added.
    int kinds() const { return used_; }
    /// The most kinds it can hold.
    static constexpr int capacity() { return Capacity; }
    /// The `index`th stack's item (0 to kinds() - 1).
    const ItemDef &itemAt(int index) const { return *items::find(stacks_[index].item); }
    /// The `index`th stack's count.
    int countAt(int index) const { return stacks_[index].count; }
    /// Goes up by one at every change (add, remove, clear, load): a view redraws when it differs
    /// from the value it last drew. Not saved.
    uint32_t changes() const { return changes_; }

    // DL_SAVE's hook (save.h, SavesItself).
    static constexpr int dlSaveBytes = Capacity * 8;
    void dlSaveWrite(uint8_t *out) const { items::writeStacks(stacks_, used_, Capacity, out); }
    void dlSaveRead(const uint8_t *in, int size)
    {
        used_ = items::readStacks(stacks_, Capacity, in, size);
        changes_++;
    }

private:
    int changed(int moved)
    {
        changes_ += moved > 0;
        return moved;
    }

    ItemStack stacks_[Capacity] = {};
    int used_ = 0;
    uint32_t changes_ = 0;
};
