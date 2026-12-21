#include "duality/flags/flag_table.h"

namespace {

constinit const FlagDef *table_ = nullptr; // constant-initialised: before the generated registration runs
constinit int count_ = 0;

} // namespace

namespace flags {

// A linear search: tables are tens of flags, and lookups happen on events, not every frame.
const FlagDef *find(uint32_t hash)
{
    for (int i = 0; i < count_; i++)
        if (table_[i].hash == hash)
            return &table_[i];
    return nullptr;
}

const FlagDef *find(const char *id) { return find(core::hashName(id)); }

int count() { return count_; }

const FlagDef &at(int index) { return table_[index]; }

void setTable(const FlagDef *table, int count)
{
    table_ = table;
    count_ = count;
}

} // namespace flags
