#include "duality/items/item_table.h"

#include <cstring>

namespace {

constinit const ItemDef *table_ = nullptr; // constant-initialised: before the generated registration runs
constinit int count_ = 0;

} // namespace

bool ItemDef::hasTag(const char *tag) const
{
    for (int i = 0; i < tagCount; i++)
        if (std::strcmp(tags[i], tag) == 0)
            return true;
    return false;
}

namespace items {

// A linear search: tables are tens of items, and lookups happen on events, not every frame.
const ItemDef *find(uint32_t hash)
{
    for (int i = 0; i < count_; i++)
        if (table_[i].hash == hash)
            return &table_[i];
    return nullptr;
}

const ItemDef *find(const char *id) { return find(core::hashName(id)); }

int kindCount() { return count_; }

const ItemDef &kindAt(int index) { return table_[index]; }

void setTable(const ItemDef *table, int count)
{
    table_ = table;
    count_ = count;
}

} // namespace items
