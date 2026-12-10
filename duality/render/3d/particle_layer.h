// One layer of a particle effect, as data (3D-21): how particles are born, move and look. Effect files
// (`effects/NAME.effect.json`) are converted into these; ParticleEmitter runs one.
//
// Ages are fractions of each particle's lifetime in 1/65536 (0 = born, 65535 = about to die), so a
// curve reads the same however long a particle lives. Curves are piecewise linear through up to 4 keys;
// each key's step to the next is kept as a reciprocal, so evaluating one costs two multiplies and no
// division (the DS's divider takes 18-34 cycles and would be needed per particle per frame).
//
// Every rate here is per second; the emitter turns them into per-frame steps once (the game runs at a
// fixed 60 frames a second).

#pragma once

#include "duality/core/math/linalg/vector3.h"
#include "duality/core/math/scalar/fixed.h"

#include <cstdint>
#include <initializer_list>

// A value over a particle's age: size (fx12 raw), alpha (0..31) or colour (rgb15, each channel
// interpolated on its own).
struct ParticleCurve
{
    static constexpr int MAX_KEYS = 4;

    struct Key
    {
        uint16_t age;  // 0..65535
        int32_t value;
    };

    uint8_t count = 0;
    uint16_t age[MAX_KEYS] = {};
    int32_t value[MAX_KEYS] = {};
    uint32_t inverseSpan[MAX_KEYS - 1] = {}; // 2^32 / (age[i + 1] - age[i]): the step to the next key

    // Keys in increasing age (equal ages allowed: a jump). One key is a constant.
    static constexpr ParticleCurve fromKeys(std::initializer_list<Key> keys)
    {
        ParticleCurve c;
        for (const Key &k : keys)
        {
            DL_ASSERT(c.count < MAX_KEYS, "ParticleCurve: more than %d keys", MAX_KEYS);
            DL_ASSERT(c.count == 0 || k.age >= c.age[c.count - 1], "ParticleCurve: keys out of order");
            c.age[c.count] = k.age;
            c.value[c.count] = k.value;
            c.count++;
        }
        c.computeSpans();
        return c;
    }
    // Works inverseSpan out from the keys (after setting count, age and value directly).
    constexpr void computeSpans()
    {
        for (int i = 0; i + 1 < count; i++)
        {
            const uint32_t span = uint32_t(age[i + 1] - age[i]);
            inverseSpan[i] = span == 0 ? 0 : uint32_t((uint64_t(1) << 32) / span);
        }
    }
    static constexpr ParticleCurve constant(int32_t v) { return fromKeys({{0, v}}); }

    // Where `a` falls: the segment's first key and how far along it, 0..65536.
    struct Position
    {
        int key;
        uint32_t t16;
    };
    constexpr Position locate(uint32_t a) const
    {
        if (count <= 1 || a <= age[0])
            return {0, 0};
        for (int i = 0; i + 1 < count; i++)
            if (a < age[i + 1])
                return {i, uint32_t((uint64_t(a - age[i]) * inverseSpan[i]) >> 16)};
        return {count - 1, 0};
    }

    constexpr int32_t valueAt(uint32_t a) const
    {
        if (count == 0)
            return 0;
        const Position p = locate(a);
        if (p.t16 == 0)
            return value[p.key];
        const int64_t d = int64_t(value[p.key + 1]) - value[p.key];
        return value[p.key] + int32_t((d * p.t16) >> 16);
    }

    // As valueAt, for rgb15 values: red, green and blue each interpolated.
    constexpr uint16_t colourAt(uint32_t a) const
    {
        if (count == 0)
            return 0x7FFF;
        const Position p = locate(a);
        const uint32_t c0 = uint32_t(value[p.key]);
        if (p.t16 == 0)
            return uint16_t(c0 & 0x7FFF);
        const uint32_t c1 = uint32_t(value[p.key + 1]);
        uint32_t out = 0;
        for (int shift = 0; shift < 15; shift += 5)
        {
            const int32_t from = int32_t((c0 >> shift) & 31), to = int32_t((c1 >> shift) & 31);
            const int32_t channel = from + int32_t(((to - from) * int32_t(p.t16)) >> 16);
            out |= uint32_t(channel) << shift;
        }
        return uint16_t(out);
    }
};

// Where particles are born, around the emitter's origin (its local space).
enum class ParticleShape : uint8_t
{
    Point,
    Sphere, // within `radius` (on it with `surfaceOnly`)
    Ring,   // in the XZ plane, within `radius` (on it with `surfaceOnly`)
    Line,   // between the origin and `lineEnd`
};

enum class ParticleBlend : uint8_t
{
    Cutout,      // alpha test: a texel is drawn whole or not at all; no IDs, any overlap
    Translucent, // 32 levels; overlapping particles blend through polygon IDs taken in turn
};

enum class ParticleAlign : uint8_t
{
    Camera,   // a square facing the camera
    Velocity, // stretched along the velocity as seen from the camera (sparks, rain)
    Ground,   // flat in the XZ plane (ripples, scorch marks)
};

struct ParticleLayerData
{
    const char *name = ""; // the layer's name in its effect ("embers" of "fire/embers")

    // Emission: a steady `rate` per second, or `burst` particles at once when started (rate 0).
    fx12 rate = 0;
    uint16_t burst = 0;

    ParticleShape shape = ParticleShape::Point;
    bool surfaceOnly = false;
    fx12 radius = 0;
    Vector3 lineEnd = {};

    // Velocity at birth: `speed` (+- `speedSpread`) in a cone of half-angle `spread` (binary radians,
    // 0 = straight along `direction`, 16384 = every direction) around `direction`, plus `radialSpeed`
    // outwards from the origin (an expanding ring).
    Vector3 direction = Vector3::UP;
    int spread = 0;
    fx12 speed = 0, speedSpread = 0;
    fx12 radialSpeed = 0;

    fx12 lifetime = 1, lifetimeSpread = 0; // seconds
    Vector3 gravity = {};                  // m/s^2
    fx12 drag = 0;                         // velocity lost per second, as a fraction (0..60)

    ParticleCurve size = ParticleCurve::constant(fx12(1).raw() / 4); // the square's side, fx12 raw
    ParticleCurve colour = ParticleCurve::constant(0x7FFF);
    ParticleCurve alpha = ParticleCurve::constant(31);

    // Texture frames of the effects atlas: `frameCount` from `firstFrame`, at `frameRate` per second,
    // looping (0: once over the lifetime). `randomFirstFrame` starts each particle at any frame.
    uint8_t firstFrame = 0, frameCount = 1;
    fx12 frameRate = 0;
    bool randomFirstFrame = false;

    ParticleBlend blend = ParticleBlend::Translucent;
    ParticleAlign align = ParticleAlign::Camera;
    fx12 stretch = 0;              // Velocity: extra length per metre per second of speed
    uint8_t idFirst = 48, idLast = 63; // Translucent: the polygon IDs particles take in turn
};
