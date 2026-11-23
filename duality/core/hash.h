// Name hashing: turns a name ("Sprite2D", "position") into a 32-bit ID.
//
// Scene files refer to types, properties and textures by these IDs instead of
// by strings or by table indices. An ID depends only on the name, so the PC
// converter and the DS agree on it no matter in which order things were
// registered or linked. Two names with the same hash are caught by
// registry::verify().
//
// FNV-1a: for each byte, XOR it into the hash, then multiply by a fixed prime.
// It's tiny, fast and good enough for a few hundred short names; it is not
// meant to be cryptographic.

#pragma once

#include <cstdint>

namespace core {

constexpr uint32_t FNV_OFFSET = 2166136261u; // 0x811c9dc5, the starting value
constexpr uint32_t FNV_PRIME = 16777619u;    // 0x01000193

// constexpr: usable at compile time (IDs in tables) and at run time (names read from files).
constexpr uint32_t hashName(const char *name)
{
    uint32_t hash = FNV_OFFSET;
    for (; *name; name++)
    {
        hash ^= uint8_t(*name);
        hash *= FNV_PRIME; // uint32_t arithmetic wraps modulo 2^32, as intended
    }
    return hash;
}

// Hash of the first `length` characters (for path segments, which aren't NUL-terminated).
constexpr uint32_t hashName(const char *name, int length)
{
    uint32_t hash = FNV_OFFSET;
    for (int i = 0; i < length; i++)
    {
        hash ^= uint8_t(name[i]);
        hash *= FNV_PRIME;
    }
    return hash;
}

} // namespace core
