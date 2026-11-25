// Save data: a plain struct kept in a file on the SD card (the DSi's own slot,
// a flashcart's card on a DS, a folder on the PC). Design: docs/save-data.html.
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
#include "duality/core/math/fixed.h"
#include "duality/core/math/vector2.h"
#include "duality/core/preprocessor.h"

#include <cstdint>
#include <iterator>
#include <type_traits>

// Bytes per save file, header included; a struct that doesn't fit is a compile error.
#ifndef DL_SAVE_BYTES
#define DL_SAVE_BYTES 4096
#endif

namespace save {

enum class Result : uint8_t
{
    Loaded,      // from the slot's file
    Recovered,   // from the leftovers of a store that was cut short (save.tmp or save.bak)
    Missing,     // no file yet (the first run): the defaults stay
    Corrupt,     // only damaged files, or another struct's: the defaults stay
    Unavailable, // no storage (no SD card, or an emulator without one)
    Stored,
    WriteFailed, // card full, removed or write-protected: the previous save is intact
    Erased,
};
const char *resultName(Result result);

// What a record holds.
enum class Type : uint8_t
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
    Type type;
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

// The storage calls (platform.h). False when there is none.
bool available();

Result loadType(const SaveType &type, void *object, const char *slot);
Result storeType(const SaveType &type, const void *object, const char *slot);
Result erase(const char *slot = "save");

template <class T>
Result load(T &object, const char *slot = "save")
{
    return loadType(dlSaveType(static_cast<const T *>(nullptr)), &object, slot);
}

template <class T>
Result store(const T &object, const char *slot = "save")
{
    return storeType(dlSaveType(static_cast<const T *>(nullptr)), &object, slot);
}

// The file's contents (also for tests): encode returns the byte count; decode
// returns Loaded, or Corrupt and leaves the object untouched.
int encode(const SaveType &type, const void *object, uint8_t *out);
Result decode(const SaveType &type, void *object, const uint8_t *in, int size);

namespace detail {

constexpr void put(uint8_t *out, uint32_t v, int bytes)
{
    for (int i = 0; i < bytes; i++)
        out[i] = uint8_t(v >> (8 * i));
}

constexpr uint32_t get(const uint8_t *in, int bytes)
{
    uint32_t v = 0;
    for (int i = 0; i < bytes; i++)
        v |= uint32_t(in[i]) << (8 * i);
    return v;
}

template <class V>
inline constexpr bool isInt = (std::is_integral_v<V> && !std::is_same_v<V, bool>) || std::is_enum_v<V>;

template <class V>
constexpr Type typeOf()
{
    if constexpr (std::is_same_v<V, bool>)
        return Type::Bool;
    else if constexpr (isInt<V>)
    {
        static_assert(sizeof(V) <= 4, "DL_SAVE: integers of up to 32 bits");
        return Type::Int;
    }
    else if constexpr (std::is_same_v<V, fx12>)
        return Type::Fx12;
    else if constexpr (std::is_same_v<V, Vector2>)
        return Type::Vector2;
    else if constexpr (std::is_same_v<V, Color>)
        return Type::Color;
    else if constexpr (std::is_array_v<V> && std::extent_v<V> > 0)
    {
        using E = std::remove_extent_t<V>;
        if constexpr (std::is_same_v<E, char>)
            return Type::String;
        else
        {
            static_assert(std::is_integral_v<E> && !std::is_array_v<E> && sizeof(E) <= 4,
                          "DL_SAVE: arrays of 8-, 16- or 32-bit integers (or char[N] for text)");
            return sizeof(E) == 1 ? Type::Array8 : sizeof(E) == 2 ? Type::Array16 : Type::Array32;
        }
    }
    else
    {
        static_assert(sizeof(V) == 0, "DL_SAVE: a member of a type that can't be saved (no pointers or nodes)");
        return Type::Int;
    }
}

template <class V>
constexpr uint16_t sizeOf()
{
    switch (typeOf<V>())
    {
    case Type::Bool: return 1;
    case Type::Color: return 2;
    case Type::Vector2: return 8;
    case Type::String:
    case Type::Array8:
    case Type::Array16:
    case Type::Array32: return uint16_t(sizeof(V));
    default: return 4;
    }
}

// An integer from its stored bits (two's complement), converted to the member's type.
template <class V>
V fromBits(uint32_t bits)
{
    if constexpr (std::is_enum_v<V>)
        return V(fromBits<std::underlying_type_t<V>>(bits));
    else if constexpr (std::is_same_v<V, bool>)
        return bits != 0;
    else if constexpr (std::is_signed_v<V>)
        return V(int32_t(bits)); // values that don't fit wrap, as conversions do since C++20
    else
        return V(bits);
}

template <class V>
uint32_t toBits(V v)
{
    if constexpr (std::is_enum_v<V>)
        return toBits(std::underlying_type_t<V>(v));
    else if constexpr (std::is_signed_v<V>)
        return uint32_t(int32_t(v));
    else
        return uint32_t(v);
}

template <class V>
void writeValue(const V &v, uint8_t *out)
{
    if constexpr (std::is_same_v<V, bool>)
        out[0] = v ? 1 : 0;
    else if constexpr (isInt<V>)
        put(out, toBits(v), 4);
    else if constexpr (std::is_same_v<V, fx12>)
        put(out, uint32_t(v.raw()), 4);
    else if constexpr (std::is_same_v<V, Vector2>)
    {
        put(out, uint32_t(v.x.raw()), 4);
        put(out + 4, uint32_t(v.y.raw()), 4);
    }
    else if constexpr (std::is_same_v<V, Color>)
        put(out, v.value, 2);
    else // an array
    {
        using E = std::remove_extent_t<V>;
        for (unsigned i = 0; i < std::extent_v<V>; i++)
            put(out + i * sizeof(E), toBits(v[i]), int(sizeof(E)));
    }
}

template <class V>
void readValue(V &v, const uint8_t *in, int size)
{
    if constexpr (std::is_same_v<V, bool>)
        v = in[0] != 0;
    else if constexpr (isInt<V>)
        v = fromBits<V>(get(in, 4));
    else if constexpr (std::is_same_v<V, fx12>)
        v = fx12::fromRaw(int32_t(get(in, 4)));
    else if constexpr (std::is_same_v<V, Vector2>)
        v = {fx12::fromRaw(int32_t(get(in, 4))), fx12::fromRaw(int32_t(get(in + 4, 4)))};
    else if constexpr (std::is_same_v<V, Color>)
        v = Color(uint16_t(get(in, 2)));
    else if constexpr (std::is_same_v<std::remove_extent_t<V>, char>)
    {
        // As much as fits, always NUL-terminated; the rest cleared.
        const int n = std::extent_v<V>;
        int i = 0;
        for (; i < n - 1 && i < size && in[i] != 0; i++)
            v[i] = char(in[i]);
        for (; i < n; i++)
            v[i] = '\0';
    }
    else // an array: the elements stored, up to its length; the rest keep their values
    {
        using E = std::remove_extent_t<V>;
        constexpr int es = int(sizeof(E));
        for (int i = 0; i < int(std::extent_v<V>) && (i + 1) * es <= size; i++)
        {
            uint32_t bits = get(in + i * es, es);
            if constexpr (std::is_signed_v<E> && es < 4) // sign-extend
                if (bits & (1u << (8 * es - 1)))
                    bits |= ~0u << (8 * es);
            v[i] = fromBits<E>(bits);
        }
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
