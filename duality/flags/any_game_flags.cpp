#include "duality/flags/any_game_flags.h"

#include "duality/core/assert.h"

#include <cstring>

namespace {

// The slot holding `flag`, or -1.
int slotOf(const FlagValue *values, int used, uint32_t flag)
{
    for (int i = 0; i < used; i++)
        if (values[i].flag == flag)
            return i;
    return -1;
}

const FlagDef &defOf(uint32_t flag)
{
    const FlagDef *def = flags::find(flag);
    if (!def)
        DL_PANIC("flags: no flag with hash %08x in data/flags.json", unsigned(flag));
    return *def;
}

} // namespace

namespace flags {

uint32_t hashOf(const char *id)
{
    const FlagDef *def = flags::find(id);
    if (!def)
        DL_PANIC("flags: no flag \"%s\" in data/flags.json", id);
    return def->hash;
}

} // namespace flags

int32_t AnyGameFlags::get(uint32_t flag) const
{
    const FlagDef &def = defOf(flag);
    const int at = slotOf(values_, used_, flag);
    return at < 0 ? def.start : values_[at].value;
}

void AnyGameFlags::set(uint32_t flag, int32_t value)
{
    const FlagDef &def = defOf(flag);
    FlagValue *values = values_;
    const int at = slotOf(values, used_, flag);
    if (at >= 0 && values[at].value == value)
        return;
    if (at < 0 && value == def.start)
        return;
    changes_++;
    if (value == def.start) // back to its start: the slot goes, the others keep their order
    {
        std::memmove(values + at, values + at + 1, sizeof(FlagValue) * size_t(used_ - at - 1));
        used_--;
        return;
    }
    if (at >= 0)
    {
        values[at].value = value;
        return;
    }
    if (used_ == capacity_)
        DL_PANIC("flags: setting %s: %d flags differ from their start already, GameFlags<%d> holds no more: raise "
                 "its size (the number of rows in data/flags.json is always enough)",
                 def.id, used_, capacity_);
    values[used_++] = {flag, value};
}

int32_t AnyGameFlags::add(uint32_t flag, int32_t amount)
{
    // Wraps rather than trapping (UBSan) on a counter pushed past 32 bits.
    const int32_t value = int32_t(uint32_t(get(flag)) + uint32_t(amount));
    set(flag, value);
    return value;
}

void AnyGameFlags::reset()
{
    changes_ += used_ > 0;
    used_ = 0;
}

void AnyGameFlags::copyFrom(const AnyGameFlags &other)
{
    used_ = other.used_ < capacity_ ? other.used_ : capacity_;
    std::memcpy(values_, other.values_, sizeof(FlagValue) * size_t(used_));
    changes_++;
}

// Words: hash, value, per held flag; unused slots are zero (a flag whose hash is 0 can't be in a
// table: the converter refuses the id).
void AnyGameFlags::writeValues(uint8_t *out) const
{
    std::memset(out, 0, size_t(capacity_) * 8);
    std::memcpy(out, values_, size_t(used_) * 8);
    static_assert(sizeof(FlagValue) == 8, "FlagValue is two little-endian words in the save");
}

void AnyGameFlags::readValues(const uint8_t *in, int size)
{
    FlagValue *values = values_;
    int used = 0;
    for (int i = 0; i + 8 <= size && used < capacity_; i += 8)
    {
        FlagValue v;
        std::memcpy(&v, in + i, 8);
        // Empty slots, removed flags, duplicates and values equal to a (changed) start drop.
        const FlagDef *def = flags::find(v.flag);
        if (v.flag == 0 || !def || v.value == def->start || slotOf(values, used, v.flag) >= 0)
            continue;
        values[used++] = v;
    }
    used_ = used;
    changes_++;
}
