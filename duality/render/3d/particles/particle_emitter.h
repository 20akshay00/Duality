// One layer's live particles (3D-21): births them from a ParticleLayerData, moves them one frame at a
// time, and keeps them oldest first in a span of the stage's ParticlePool.
//
// Storage: the particles stay packed at the front of the span, oldest first, so drawing in order draws
// the newest last (on top, among translucent ones). Each step compacts out the dead in the same pass
// that moves the living. When the span is full, a birth replaces the oldest living particle: a layer
// given less room than it asked for (the pool was short) thins out instead of stopping.
//
// Costs per living particle per frame: 3 adds for gravity, 3 multiplies for drag (when set), 3 for the
// move, and one copy when an older particle died. Births cost a few random numbers and, in a cone, a
// square root.

#pragma once

#include "duality/core/math/linalg/transform3d.h"
#include "duality/core/random.h"
#include "duality/render/3d/particles/particle_layer.h"

#include <cstdint>

struct Particle
{
    Vector3 position;  // world space, or the node's space when it draws in local space
    Vector3 velocity;  // metres per second
    uint16_t age;      // fraction of the lifetime, 1/65536
    uint16_t ageStep;  // added each frame: 65536 / (lifetime x 60)
    uint16_t ticks;    // frames since birth (texture animation)
    uint8_t frame;     // the frame it started on, counted from the layer's first
    uint8_t unused = 0;
};

class ParticleEmitter
{
public:
    // Per-layer adjustments from code; they apply to particles born after the change (tint: also to
    // the living, since colour is read when drawing).
    struct Overrides
    {
        uint16_t tint = 0x7FFF; // multiplies the colour curve, channel by channel
        fx12 speedScale = 1;
        fx12 emissionScale = 1; // scales `rate` and `burst`
    };

    // Starts the layer over (no particles), drawing on `storage` (`capacity` particles, may be 0).
    void start(const ParticleLayerData *data, Particle *storage, int capacity, uint32_t seed);
    void stop() { data_ = nullptr; alive_ = 0; }

    // One frame: moves and ages the living, then, when `emitting`, gives birth (a burst only on the
    // first emitting step after start() or restart()). Births are placed by `spawnFrom` (the node's
    // global transform in world space, identity in local space).
    void step(const Transform3D &spawnFrom, bool emitting);
    void restart() { burstDone_ = false; emissionCarry_ = 0; } // a one-shot again (keeps the living)
    void clear() { alive_ = 0; }

    // How many particles this layer can have alive at once (what to ask the pool for).
    static int capacityWanted(const ParticleLayerData &data, fx12 emissionScale = 1);

    const ParticleLayerData *data() const { return data_; }
    Overrides overrides;
    int alive() const { return alive_; }
    int capacity() const { return capacity_; }
    const Particle *particles() const { return particles_; }
    Particle *storage() const { return particles_; }
    bool burstDone() const { return burstDone_; }

    // The colour a particle is drawn with: the curve at its age times the tint.
    uint16_t colourOf(const Particle &p) const
    {
        const uint32_t c = data_->colour.colourAt(p.age);
        const uint32_t t = overrides.tint;
        if (t == 0x7FFF)
            return uint16_t(c);
        uint32_t out = 0;
        for (int shift = 0; shift < 15; shift += 5) // (c x (t + 1)) / 32: a tint of 31 leaves c as it is
            out |= ((((c >> shift) & 31) * (((t >> shift) & 31) + 1)) >> 5) << shift;
        return uint16_t(out);
    }
    // Its frame, counted from the layer's first.
    int frameOf(const Particle &p) const;

private:
    void spawn(Particle &p, const Transform3D &spawnFrom);
    Vector3 randomDirection();

    const ParticleLayerData *data_ = nullptr;
    Particle *particles_ = nullptr;
    int capacity_ = 0;
    int alive_ = 0;
    int emissionCarry_ = 0; // fraction of a particle owed to the next frame, 1/4096
    bool burstDone_ = false;
    Random random_;
    // From data_, once at start(): per-frame steps, and the cone's frame around `direction`.
    Vector3 gravityStep_, axis_, across1_, across2_;
    fx12 dragFactor_ = 1;
    fx12 cosSpread_ = 1;
};
