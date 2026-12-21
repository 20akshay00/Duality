// AnyItemBag: an ItemBag (item_bag.h) of any capacity. ItemBag<N> holds the stacks; everything else
// is here, once for every N, so code that can't be a template on N takes an `AnyItemBag &`: a
// story's item functions (nodes/dialogue/story_item_functions.h), the editor's scratch bag.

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
uint32_t hashOf(const char *id); // panics if data/items.json has no such item
} // namespace items

/// An item bag of any capacity: what `ItemBag<N>` can do, for code that takes bags of every size.
class AnyItemBag
{
public:
    AnyItemBag(const AnyItemBag &) = delete; // ItemBag copies its own stacks
    AnyItemBag &operator=(const AnyItemBag &) = delete;

    /// Adds up to `count` of the item; returns how many went in (fewer if the item's max is
    /// reached or the bag has no room for another kind). Panics on an id data/items.json doesn't list.
    int add(const char *id, int count = 1) { return add(items::hashOf(id), count); }
    int add(uint32_t item, int count = 1);
    /// Takes up to `count` of the item away; returns how many were taken.
    int remove(const char *id, int count = 1) { return remove(items::hashOf(id), count); }
    int remove(uint32_t item, int count = 1);
    /// How many of the item the bag holds (0 if none).
    int count(const char *id) const { return count(items::hashOf(id)); }
    int count(uint32_t item) const;
    /// True if the bag holds at least `count` of the item.
    bool has(const char *id, int count = 1) const { return this->count(id) >= count; }
    /// Empties the bag.
    void clear();

    /// How many kinds of item the bag holds (its stacks), in the order first added.
    int kinds() const { return used_; }
    /// The most kinds it can hold.
    int capacity() const { return capacity_; }
    /// The `index`th stack's item (0 to kinds() - 1).
    const ItemDef &itemAt(int index) const { return *items::find(stacks_[index].item); }
    /// The `index`th stack's count.
    int countAt(int index) const { return stacks_[index].count; }
    /// Goes up by one at every change (add, remove, clear, load): a view redraws when it differs
    /// from the value it last drew. Not saved.
    uint32_t changes() const { return changes_; }

protected:
    AnyItemBag(ItemStack *stacks, int capacity) : stacks_(stacks), capacity_(capacity) {}
    ~AnyItemBag() = default;
    void copyFrom(const AnyItemBag &other); // the stacks that fit, and a change
    // The save's words: each stack's hash and count, the unused ones zero (capacity_ x 8 bytes).
    void writeStacks(uint8_t *out) const;
    void readStacks(const uint8_t *in, int size);

private:
    ItemStack *stacks_; // ItemBag's array
    int capacity_;
    int used_ = 0;
    uint32_t changes_ = 0;
};
