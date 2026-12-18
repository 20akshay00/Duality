// One Particles2D's live particles (F5): births them from the node's settings, moves them one frame at a
// time, and keeps them oldest first in a fixed array of MAX_PARTICLES.
//
// Emission runs in cycles one lifetime long, as in Godot: `amount` particles a cycle, spread evenly over it
// or all at its start (`explosive`). At most `amount` are alive: past it, births wait (a cycle's first
// particle is born even when the rate is under one a frame, which could otherwise exceed it).
//
// Velocities and gravity are kept per frame (the game runs at a fixed 60 frames a second), so a step is
// adds and, with drag, two multiplies per particle; no division per particle. Births cost a few random
// numbers, one division (the age step) and, in a circle, a square root.

#pragma once

#include "duality/core/math/linalg/transform.h"
#include "duality/core/random.h"

#include <cstdint>

/// Where a Particles2D's particles are born, around its origin.
enum class EmissionShape2D : uint8_t
{
    /// All at the node's origin.
    Point,
    /// Anywhere in a rectangle `emissionRectSize` wide and high, centred on the origin.
    Rectangle,
    /// Anywhere in a circle of `emissionRadius`.
    Circle,
};

// The node's settings, copied each frame (the node's fields may change at any time).
struct ParticleSettings2D
{
    int amount = 16;            // 1 .. MAX_PARTICLES
    fx12 lifetime = 1;          // seconds
    fx12 lifetimeRandomness = 0; // 0..1: a particle lives up to this fraction less
    bool explosive = false;
    EmissionShape2D shape = EmissionShape2D::Point;
    Vector2 rectSize;
    fx12 radius = 0;
    int direction = -8192;      // binary radians (up)
    int spread = 0;             // binary radians either side of `direction`
    fx12 speed = 0;             // pixels per second
    fx12 speedRandomness = 0;   // 0..1
    Vector2 gravity;            // pixels per second per second
    fx12 drag = 0;              // fraction of the velocity lost per second, 0..60
    int frameCount = 1;         // the texture's
    fx12 frameRate = 0;         // frames per second; 0: once over the lifetime
    bool randomFirstFrame = false;
};

struct Particle2D
{
    Vector2 position;  // in the world, or in the node's space with localCoords
    Vector2 velocity;  // pixels per frame
    fx12 frameClock;   // frameRate > 0: the frame, counting up; 0: the first frame
    uint32_t age;      // fraction of the lifetime, 1/65536; dies at 65536
    uint32_t ageStep;  // added each frame
};

class ParticleEmitter2D
{
public:
    static constexpr int MAX_PARTICLES = 64;

    explicit ParticleEmitter2D(uint32_t seed = 1) : random_(seed) {}

    // One frame: moves and ages the living, then, when `emitting`, gives birth. Births are placed by
    // `spawnFrom` (the node's global transform in world space, identity in local space). True when an
    // emission cycle (one lifetime) ended this frame.
    bool step(const ParticleSettings2D &s, const Transform2D &spawnFrom, bool emitting);
    // Starts a new cycle at the next emitting step (an explosive burst again); keeps the living.
    void restartCycle() { cycleFrame_ = 0; emissionCarry_ = 0; }
    void clear() { alive_ = 0; }

    int alive() const { return alive_; }
    const Particle2D *particles() const { return particles_; }
    // The texture frame particle `p` shows (0 .. frameCount - 1), for the settings' frameCount and frameRate.
    static int frameOf(const Particle2D &p, int frameCount, fx12 frameRate);
    static int lifetimeFrames(fx12 lifetime);

private:
    void spawn(Particle2D &p, const ParticleSettings2D &s, const Transform2D &spawnFrom, int lifeFrames);

    Particle2D particles_[MAX_PARTICLES];
    int alive_ = 0;
    int cycleFrame_ = 0;    // frames into the current cycle
    int emissionCarry_ = 0; // fraction of a particle owed to the next frame, 1/4096
    Random random_;
};
