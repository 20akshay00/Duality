#include "duality/items/any_item_bag.h"

#include "duality/core/assert.h"

#include <cstring>

namespace {

// The stack holding `item`, or -1.
int stackOf(const ItemStack *stacks, int used, uint32_t item)
{
    for (int i = 0; i < used; i++)
        if (stacks[i].item == item)
            return i;
    return -1;
}

constexpr int32_t NO_LIMIT = 0x7fffffff;

} // namespace

namespace items {

uint32_t hashOf(const char *id)
{
    const ItemDef *def = items::find(id);
    if (!def)
        DL_PANIC("items: no item \"%s\" in data/items.json", id);
    return def->hash;
}

} // namespace items

int AnyItemBag::add(uint32_t item, int count)
{
    ItemStack *stacks = stacks_;
    int &used = used_;
    const int capacity = capacity_;
    const ItemDef *def = items::find(item);
    if (!def)
        DL_PANIC("items: no item with hash %08x in data/items.json", unsigned(item));
    if (count <= 0)
        return 0;
    const int32_t max = def->max > 0 ? def->max : NO_LIMIT;
    int at = stackOf(stacks, used, item);
    if (at < 0)
    {
        if (used == capacity)
            return 0; // no room for another kind
        at = used++;
        stacks[at] = {item, 0};
    }
    const int32_t room = max - stacks[at].count;
    const int added = count < room ? count : room;
    stacks[at].count += added;
    changes_ += added > 0;
    return added;
}

int AnyItemBag::remove(uint32_t item, int count)
{
    ItemStack *stacks = stacks_;
    int &used = used_;
    const int at = stackOf(stacks, used, item);
    if (at < 0 || count <= 0)
        return 0;
    const int taken = count < stacks[at].count ? count : stacks[at].count;
    stacks[at].count -= taken;
    if (stacks[at].count == 0) // the stack goes; the others keep their order
    {
        std::memmove(stacks + at, stacks + at + 1, sizeof(ItemStack) * (used - at - 1));
        used--;
    }
    changes_ += taken > 0;
    return taken;
}

int AnyItemBag::count(uint32_t item) const
{
    const int at = stackOf(stacks_, used_, item);
    return at < 0 ? 0 : stacks_[at].count;
}

void AnyItemBag::clear()
{
    changes_ += used_ > 0;
    used_ = 0;
}

void AnyItemBag::copyFrom(const AnyItemBag &other)
{
    used_ = other.used_ < capacity_ ? other.used_ : capacity_;
    std::memcpy(stacks_, other.stacks_, sizeof(ItemStack) * size_t(used_));
    changes_++;
}

// Words: hash, count, per stack; unused stacks are zero (an item whose hash is 0 can't be in a
// table: the converter refuses it).
void AnyItemBag::writeStacks(uint8_t *out) const
{
    std::memset(out, 0, size_t(capacity_) * 8);
    std::memcpy(out, stacks_, size_t(used_) * 8);
    static_assert(sizeof(ItemStack) == 8, "ItemStack is two little-endian words in the save");
}

void AnyItemBag::readStacks(const uint8_t *in, int size)
{
    ItemStack *stacks = stacks_;
    const int capacity = capacity_;
    int used = 0;
    for (int i = 0; i + 8 <= size && used < capacity; i += 8)
    {
        ItemStack s;
        std::memcpy(&s, in + i, 8);
        // Empty stacks, removed items, duplicates and bad counts (a damaged or foreign save) drop.
        if (s.count <= 0 || !items::find(s.item) || stackOf(stacks, used, s.item) >= 0)
            continue;
        const int32_t max = items::find(s.item)->max;
        if (max > 0 && s.count > max)
            s.count = max;
        stacks[used++] = s;
    }
    used_ = used;
    changes_++;
}
