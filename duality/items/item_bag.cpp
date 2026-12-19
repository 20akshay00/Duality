#include "duality/items/item_bag.h"

#include "duality/core/assert.h"

#include <cstring>

namespace items {

namespace {

int find(const ItemStack *stacks, int used, uint32_t item)
{
    for (int i = 0; i < used; i++)
        if (stacks[i].item == item)
            return i;
    return -1;
}

constexpr int32_t NO_LIMIT = 0x7fffffff;

} // namespace

uint32_t hashOf(const char *id)
{
    const ItemDef *def = items::find(id);
    if (!def)
        DL_PANIC("items: no item \"%s\" in items.json", id);
    return def->hash;
}

int addTo(ItemStack *stacks, int &used, int capacity, uint32_t item, int count)
{
    const ItemDef *def = items::find(item);
    if (!def)
        DL_PANIC("items: no item with hash %08x in items.json", unsigned(item));
    if (count <= 0)
        return 0;
    const int32_t max = def->max > 0 ? def->max : NO_LIMIT;
    int at = find(stacks, used, item);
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
    return added;
}

int removeFrom(ItemStack *stacks, int &used, uint32_t item, int count)
{
    const int at = find(stacks, used, item);
    if (at < 0 || count <= 0)
        return 0;
    const int taken = count < stacks[at].count ? count : stacks[at].count;
    stacks[at].count -= taken;
    if (stacks[at].count == 0) // the stack goes; the others keep their order
    {
        std::memmove(stacks + at, stacks + at + 1, sizeof(ItemStack) * (used - at - 1));
        used--;
    }
    return taken;
}

int countIn(const ItemStack *stacks, int used, uint32_t item)
{
    const int at = find(stacks, used, item);
    return at < 0 ? 0 : stacks[at].count;
}

// Words: hash, count, per stack; unused stacks are zero (an item whose hash is 0 can't be in a
// table: the converter refuses it).
void writeStacks(const ItemStack *stacks, int used, int capacity, uint8_t *out)
{
    std::memset(out, 0, size_t(capacity) * 8);
    std::memcpy(out, stacks, size_t(used) * 8);
    static_assert(sizeof(ItemStack) == 8, "ItemStack is two little-endian words in the save");
}

int readStacks(ItemStack *stacks, int capacity, const uint8_t *in, int size)
{
    int used = 0;
    for (int i = 0; i + 8 <= size && used < capacity; i += 8)
    {
        ItemStack s;
        std::memcpy(&s, in + i, 8);
        // Empty stacks, removed items, duplicates and bad counts (a damaged or foreign save) drop.
        if (s.count <= 0 || !items::find(s.item) || find(stacks, used, s.item) >= 0)
            continue;
        const int32_t max = items::find(s.item)->max;
        if (max > 0 && s.count > max)
            s.count = max;
        stacks[used++] = s;
    }
    return used;
}

} // namespace items
