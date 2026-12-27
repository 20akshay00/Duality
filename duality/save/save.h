// Save data: a plain struct kept in a file on the SD card (the DSi's own slot,
// a flashcart's card on a DS, a folder on the PC). Design: docs/learning/save-data.html.
//
//     struct Progress { int best = 0; bool musicOn = true; char name[12] = "PLAYER"; };
//     DL_SAVE(Progress, best, musicOn, name)       // in the header, after the struct
//
//     Progress progress;                           // a global: it outlives every scene
//     save::load(progress);                        // at start-up; missing fields keep their defaults
//     save::store(progress);                       // at a quiet moment: it blocks
//
// Only the listed members are saved. Their types: integers and enums of up to
// 32 bits, bool, fx12, Vector2, Color, char[N] (a string), and fixed arrays of 8-,
// 16- and 32-bit integers. Each is written as a record named by the hash of its
// member's name, so a later version of the game may add, remove, reorder or resize
// fields and still load older saves (and the other way round):
//   - a record with no matching member is skipped;
//   - a member with no record keeps its default;
//   - a record whose type changed is skipped;
//   - arrays and strings take what fits (the rest keeps its defaults).
// A struct renamed in C++ keeps its saves with DL_SAVE_AS(NewName, "OldName", ...).
//
// Files per slot ("save" -> save.sav): a store writes save.tmp, renames save.sav to
// save.bak, save.tmp to save.sav, and removes save.bak; a load takes the first of
// save.sav, save.tmp, save.bak whose checksum is right. Whenever the power goes,
// one complete save is on the card. Nothing here panics on a bad card: results say
// what happened, and the struct keeps its values unless a load succeeds.

#pragma once

#include "duality/core/color.h"
#include "duality/core/hash.h"
#include "duality/core/math/linalg/vector2.h"
#include "duality/core/math/scalar/fixed.h"
#include "duality/core/memory/engine_limits.h" // DL_SAVE_BYTES
#include "duality/core/preprocessor.h"

#include <algorithm>
#include <bit>
#include <concepts>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <type_traits>

/// @page Save data
/// Keeps a plain struct in a file on the SD card: the DSi's own slot, a flashcart's card on a
/// DS, a folder on the PC.
///
/// Declare the struct, list the members to save with the DL_SAVE macro after it (in the same
/// header), and load and store it:
///
///     struct Progress { int best = 0; bool musicOn = true; char name[12] = "PLAYER"; };
///     DL_SAVE(Progress, best, musicOn, name)
///
///     inline Progress progress;     // a global: it outlives every scene
///     save::load(progress);         // at start-up; missing members keep their defaults
///     save::store(progress);        // at a quiet moment: it blocks for a moment
///
/// On a DSi, a node's `onPowerButton()` is the last chance to store before the console resets.
///
/// Only the listed members are saved. Their types: integers and enums of up to 32 bits, bool,
/// fx12, Vector2, Color, char[N] (a string), fixed arrays of 8-, 16- and 32-bit integers, and
/// an ItemBag, GameFlags or MapChanges; another type is a compile error. A save file holds 4096 bytes (raise it in Project
/// Settings > Engine limits); a struct that doesn't fit is a compile error.
///
/// Later versions of the game may add, remove, reorder or resize members and still load older
/// saves (and the other way round): a saved value with no member is skipped, a member with no
/// saved value keeps its default, a member whose type changed keeps its default, and arrays
/// and strings take what fits. A struct renamed in C++ keeps its saves with
/// `DL_SAVE_AS(NewName, "OldName", members...)`.
///
/// Whenever the power goes, one complete save is on the card. Nothing here panics on a bad
/// card: the results say what happened, and the struct keeps its values unless a load succeeds.

namespace save {

/// What a load, store or erase did.
enum class Result : uint8_t
{
    Loaded,      ///< Read from the slot's file.
    Recovered,   ///< Read from the leftovers of a store that was cut short (save.tmp or save.bak).
    Missing,     ///< No file yet (the first run): the defaults stay.
    Corrupt,     ///< Only damaged files, or another struct's: the defaults stay.
    Unavailable, ///< No storage (no SD card, or an emulator without one).
    Stored,      ///< Written.
    WriteFailed, ///< Card full, removed or write-protected: the previous save is intact.
    Erased,      ///< The slot's files are gone.
};
/// The result's name as text ("Loaded", "WriteFailed", ...), for messages.
const char *resultName(Result result);

// What a record holds.
enum class ValueType : uint8_t
{
    Int,   // 4 bytes: any integer or enum of up to 32 bits
    Bool,  // 1
    Fx12,  // 4: raw
    Vector2,  // 8: raw x, raw y
    Color, // 2: rgb15
    String,  // N: a char[N], NUL-terminated
    Array8,  // N x 1
    Array16, // N x 2
    Array32, // N x 4
};

// One saved member: how to write it and read it back. Made by DL_SAVE.
struct Field
{
    const char *name;
    uint32_t id; // core::hashName(name)
    ValueType type;
    uint16_t size;                                      // bytes it writes
    void (*write)(const void *object, uint8_t *out);    // `size` bytes
    void (*read)(void *object, const uint8_t *in, int size); // a record of `type`, of any size
};

struct SaveType
{
    const char *name;
    uint32_t id;
    const Field *fields;
    int count;
};

constexpr int HEADER_BYTES = 20;
constexpr int RECORD_HEADER_BYTES = 7;

// The storage calls (platform.h).
/// True if there is storage to save on (an SD card, or the PC's folder).
bool available();

Result loadType(const SaveType &type, void *object, const char *slot);
Result storeType(const SaveType &type, const void *object, const char *slot);
/// Whether `slot` holds a save, of any struct: what a title screen asks before it offers Continue.
///
/// A damaged file doesn't count. It reads the whole file from the card, so ask once, when a menu opens.
bool exists(const char *slot = "save");
/// Copies the save in `from` over the one in `to`; returns Stored, or why it couldn't.
///
/// If it fails, the save in `to` is intact. It blocks while the card is read and written.
Result copy(const char *from, const char *to);
/// Deletes the save in `slot`; returns Erased, or why it couldn't.
Result erase(const char *slot = "save");

/// Reads `object` (a DL_SAVE struct) from the save in `slot`; returns Loaded or Recovered, or
/// why it couldn't.
///
/// The struct changes only if the load succeeds; members the save doesn't have keep their
/// values. A game may keep several saves in slots of its own names ("save" is the file
/// save.sav).
template <class T>
Result load(T &object, const char *slot = "save")
{
    return loadType(dlSaveType(static_cast<const T *>(nullptr)), &object, slot);
}

/// Writes `object` (a DL_SAVE struct) to the save in `slot`; returns Stored, or why it couldn't.
///
/// It blocks while the card is written: call it at a quiet moment (a menu, the end of a
/// level), not every frame. If it fails, the previous save is intact.
template <class T>
Result store(const T &object, const char *slot = "save")
{
    return storeType(dlSaveType(static_cast<const T *>(nullptr)), &object, slot);
}

// The file's contents (also for tests): encode returns the byte count; decode
// returns Loaded, or Corrupt and leaves the object untouched.
int encode(const SaveType &type, const void *object, uint8_t *out);
Result decode(const SaveType &type, void *object, const uint8_t *in, int size);

// The file is little-endian, as the DS (ARM) and the PC (x86) are: values are
// copied as they are in memory.
static_assert(std::endian::native == std::endian::little, "save: the file format assumes a little-endian machine");

namespace detail {

// A value's bytes into the file, and back (any alignment).
template <class V>
void put(uint8_t *out, V v)
{
    std::memcpy(out, &v, sizeof v);
}

template <class V>
V get(const uint8_t *in)
{
    V v;
    std::memcpy(&v, in, sizeof v);
    return v;
}

template <class V>
inline constexpr bool isInt = (std::is_integral_v<V> && !std::is_same_v<V, bool>) || std::is_enum_v<V>;

// A type that saves itself as an array of 32-bit words (ItemBag): `dlSaveBytes` (a multiple of
// 4), `dlSaveWrite(out)` writing that many bytes, `dlSaveRead(in, size)` taking a record of any
// size. It is stored as an Array32 record, so it may grow or shrink between versions as arrays do.
template <class V>
concept SavesItself = requires(V &v, const V &c, uint8_t *out, const uint8_t *in, int size) {
    { V::dlSaveBytes } -> std::convertible_to<int>;
    c.dlSaveWrite(out);
    v.dlSaveRead(in, size);
};

template <class V>
constexpr ValueType typeOf()
{
    if constexpr (SavesItself<V>)
    {
        static_assert(V::dlSaveBytes % 4 == 0, "DL_SAVE: a type that saves itself writes whole 32-bit words");
        return ValueType::Array32;
    }
    else if constexpr (std::is_same_v<V, bool>)
        return ValueType::Bool;
    else if constexpr (isInt<V>)
    {
        static_assert(sizeof(V) <= 4, "DL_SAVE: integers of up to 32 bits");
        return ValueType::Int;
    }
    else if constexpr (std::is_same_v<V, fx12>)
        return ValueType::Fx12;
    else if constexpr (std::is_same_v<V, Vector2>)
        return ValueType::Vector2;
    else if constexpr (std::is_same_v<V, Color>)
        return ValueType::Color;
    else if constexpr (std::is_array_v<V> && std::extent_v<V> > 0)
    {
        using E = std::remove_extent_t<V>;
        if constexpr (std::is_same_v<E, char>)
            return ValueType::String;
        else
        {
            static_assert(std::is_integral_v<E> && !std::is_array_v<E> && sizeof(E) <= 4,
                          "DL_SAVE: arrays of 8-, 16- or 32-bit integers (or char[N] for text)");
            return sizeof(E) == 1 ? ValueType::Array8 : sizeof(E) == 2 ? ValueType::Array16 : ValueType::Array32;
        }
    }
    else
    {
        static_assert(sizeof(V) == 0, "DL_SAVE: a member of a type that can't be saved (no pointers or nodes)");
        return ValueType::Int;
    }
}

template <class V>
constexpr uint16_t sizeOf()
{
    if constexpr (SavesItself<V>)
        return uint16_t(V::dlSaveBytes);
    switch (typeOf<V>())
    {
    case ValueType::Bool: return 1;
    case ValueType::Color: return 2;
    case ValueType::Vector2: return 8;
    case ValueType::String:
    case ValueType::Array8:
    case ValueType::Array16:
    case ValueType::Array32: return uint16_t(sizeof(V));
    default: return 4;
    }
}

// Integers and enums are stored as int32_t. Since C++20 integer conversions wrap
// (two's complement), so static_cast both ways keeps every value of up to 32 bits.
template <class V>
void writeValue(const V &v, uint8_t *out)
{
    if constexpr (SavesItself<V>)
        v.dlSaveWrite(out);
    else if constexpr (std::is_same_v<V, bool>)
        out[0] = v ? 1 : 0;
    else if constexpr (isInt<V>)
        put(out, static_cast<int32_t>(v));
    else if constexpr (std::is_same_v<V, fx12>)
        put(out, v.raw());
    else if constexpr (std::is_same_v<V, Vector2>)
    {
        put(out, v.x.raw());
        put(out + 4, v.y.raw());
    }
    else if constexpr (std::is_same_v<V, Color>)
        put(out, v.value);
    else // a string or an array of integers: its bytes
        std::memcpy(out, v, sizeof v);
}

template <class V>
void readValue(V &v, const uint8_t *in, int size)
{
    if constexpr (SavesItself<V>)
        v.dlSaveRead(in, size);
    else if constexpr (std::is_same_v<V, bool>)
        v = in[0] != 0;
    else if constexpr (isInt<V>)
        v = static_cast<V>(get<int32_t>(in));
    else if constexpr (std::is_same_v<V, fx12>)
        v = fx12::fromRaw(get<int32_t>(in));
    else if constexpr (std::is_same_v<V, Vector2>)
        v = {fx12::fromRaw(get<int32_t>(in)), fx12::fromRaw(get<int32_t>(in + 4))};
    else if constexpr (std::is_same_v<V, Color>)
        v = Color(get<uint16_t>(in));
    else if constexpr (std::is_same_v<std::remove_extent_t<V>, char>)
    {
        // As much as fits, up to the stored NUL; always NUL-terminated, the rest cleared.
        const size_t n = std::extent_v<V>;
        const size_t length = strnlen(reinterpret_cast<const char *>(in), std::min(n - 1, size_t(size)));
        std::memcpy(v, in, length);
        std::memset(v + length, 0, n - length);
    }
    else // an array: the elements stored, up to its length; the rest keep their values
    {
        using E = std::remove_extent_t<V>;
        const size_t count = std::min(std::extent_v<V>, size_t(size) / sizeof(E));
        if constexpr (std::is_same_v<E, bool>) // a byte other than 0 or 1 isn't a valid bool
            for (size_t i = 0; i < count; i++)
                v[i] = in[i] != 0;
        else
            std::memcpy(v, in, count * sizeof(E));
    }
}

template <class T, auto Member>
void writeField(const void *object, uint8_t *out)
{
    writeValue(static_cast<const T *>(object)->*Member, out);
}

template <class T, auto Member>
void readField(void *object, const uint8_t *in, int size)
{
    readValue(static_cast<T *>(object)->*Member, in, size);
}

template <class T, auto Member>
constexpr Field field(const char *name)
{
    using V = std::remove_cvref_t<decltype(std::declval<T &>().*Member)>;
    return {name, core::hashName(name), typeOf<V>(), sizeOf<V>(), &writeField<T, Member>, &readField<T, Member>};
}

constexpr bool uniqueIds(const Field *fields, int count)
{
    for (int i = 0; i < count; i++)
        for (int j = 0; j < i; j++)
            if (fields[i].id == fields[j].id)
                return false;
    return true;
}

constexpr int encodedBytes(const Field *fields, int count)
{
    int n = HEADER_BYTES;
    for (int i = 0; i < count; i++)
        n += RECORD_HEADER_BYTES + fields[i].size;
    return n;
}

} // namespace detail
} // namespace save

// Register a struct for saving: its name and the members to save. Put it in the
// header, after the struct (it defines an inline function the calls above find).
#define DL_SAVE(Struct, ...) DL_SAVE_AS(Struct, #Struct, __VA_ARGS__)

// The same, with the name written into the file (a renamed struct keeps its saves).
#define DL_SAVE_AS(Struct, savedName, ...)                                                          \
    inline const ::save::SaveType &dlSaveType(const Struct *)                                       \
    {                                                                                               \
        using Self = Struct;                                                                        \
        static constexpr ::save::Field fields[] = {DL_FOR_EACH(DL_SAVE_FIELD_, __VA_ARGS__)};       \
        static_assert(::save::detail::uniqueIds(fields, int(std::size(fields))),                    \
                      "DL_SAVE: a member is listed twice (or two names hash alike)");               \
        static_assert(::save::detail::encodedBytes(fields, int(std::size(fields))) <= DL_SAVE_BYTES, \
                      "DL_SAVE: the struct doesn't fit in DL_SAVE_BYTES");                         \
        static constexpr ::save::SaveType type{savedName, ::core::hashName(savedName), fields,      \
                                               int(std::size(fields))};                             \
        return type;                                                                                \
    }

#define DL_SAVE_FIELD_(member) ::save::detail::field<Self, &Self::member>(#member),
