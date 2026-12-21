// AnyGameFlags: a GameFlags (game_flags.h) of any capacity. GameFlags<N> holds the values; everything
// else is here, once for every N, so code that can't be a template on N takes an `AnyGameFlags &`:
// ink's flag functions (nodes/dialogue/story_functions.h), the editor's scratch flags.
//
// Only flags that differ from their start are held, as (hash, value) pairs: a flag nobody set reads
// as its start without a slot, and a flag set back to its start gives its slot up.

#pragma once

#include "duality/flags/flag_table.h"

#include <concepts>
#include <cstdint>

/// One flag that differs from its start, and its value.
struct FlagValue
{
    uint32_t flag; // FlagDef::hash
    int32_t value; // never the flag's start while it is held
};

namespace flags {
uint32_t hashOf(const char *id); // panics if data/flags.json has no such flag
} // namespace flags

/// A row of the generated `tables::flags` (`tables::flags::boss_beaten`), or anything with an id and
/// its hash: GameFlags' functions take one, so a misspelled flag fails to compile.
template <class Row>
concept FlagRow = requires(const Row &row) {
    { row.hash } -> std::convertible_to<uint32_t>;
    { row.id } -> std::convertible_to<const char *>;
};

/// The game's flags with any capacity: what `GameFlags<N>` can do, for code that takes every size.
class AnyGameFlags
{
public:
    AnyGameFlags(const AnyGameFlags &) = delete; // GameFlags copies its own values
    AnyGameFlags &operator=(const AnyGameFlags &) = delete;

    /// The flag's value: its start (data/flags.json's `start` column) until the game sets it.
    /// Panics on a flag data/flags.json doesn't list.
    int32_t get(const char *id) const { return get(flags::hashOf(id)); }
    int32_t get(uint32_t flag) const;
    int32_t get(const FlagRow auto &row) const { return get(row.hash); }
    /// True if the flag's value isn't 0 (a flag that is only on or off).
    bool isSet(const char *id) const { return get(id) != 0; }
    bool isSet(const FlagRow auto &row) const { return get(row.hash) != 0; }
    /// Sets the flag's value (`true` is 1). Panics if more flags than the capacity would differ
    /// from their start: raise N in `GameFlags<N>`.
    void set(const char *id, int32_t value = 1) { set(flags::hashOf(id), value); }
    void set(uint32_t flag, int32_t value = 1);
    void set(const FlagRow auto &row, int32_t value = 1) { set(row.hash, value); }
    /// Adds `amount` (negative takes away) to a flag used as a counter; returns its new value.
    int32_t add(const char *id, int32_t amount = 1) { return add(flags::hashOf(id), amount); }
    int32_t add(uint32_t flag, int32_t amount = 1);
    int32_t add(const FlagRow auto &row, int32_t amount = 1) { return add(row.hash, amount); }
    /// Puts every flag back to its start (a new game).
    void reset();

    /// How many flags differ from their start now, and the most that may.
    int changed() const { return used_; }
    int capacity() const { return capacity_; }
    /// Goes up by one at every change (set, add, reset, load): a view redraws when it differs
    /// from the value it last drew. Not saved.
    uint32_t changes() const { return changes_; }

protected:
    AnyGameFlags(FlagValue *values, int capacity) : values_(values), capacity_(capacity) {}
    ~AnyGameFlags() = default;
    void copyFrom(const AnyGameFlags &other); // the values that fit, and a change
    // The save's words: each held flag's hash and value, the unused slots zero (capacity_ x 8 bytes).
    void writeValues(uint8_t *out) const;
    void readValues(const uint8_t *in, int size);

private:
    FlagValue *values_; // GameFlags' array
    int capacity_;
    int used_ = 0;
    uint32_t changes_ = 0;
};
