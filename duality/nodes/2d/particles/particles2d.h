// Particles2D (F5): a Sprite2D whose picture is drawn once per living particle. The texture, its screens
// and their VRAM references are Sprite2D's; the Renderer (nodes/servers/renderer.cpp, collect) adds one
// unrotated sprite per particle instead of one for the node. Particles move in engineProcess, before the
// game's process(): births are placed by the global transform of the frame before.

#pragma once

#include "duality/nodes/2d/canvas/sprite2d.h"
#include "duality/nodes/2d/particles/particle_emitter2d.h"
#include "duality/nodes/object/signal.h"
#include "duality/nodes/tree/idle_frames.h"

DL_ENUM(EmissionShape2D,
        DL_ENUM_VALUE(EmissionShape2D, Point),
        DL_ENUM_VALUE(EmissionShape2D, Rectangle),
        DL_ENUM_VALUE(EmissionShape2D, Circle))

/// Dust, sparks, explosions: up to 64 copies of a small picture that are born, fly and disappear.
///
/// Each particle is a hardware sprite showing one of the texture's frames. The frames carry the look
/// over a particle's life: with `frameRate` 0 they are played once from birth to death, so a strip that
/// shrinks or thins out makes particles that shrink or fade. Particles are never rotated or scaled, so
/// they take none of the screen's 32 rotation matrices.
///
/// Each cycle of one `lifetime` emits `amount` particles: spread evenly (a trail, a fountain) or all
/// at once (`explosive`). With `oneShot`, one cycle is emitted, `emitting` turns off, and `finished`
/// follows when the last particle dies.
///
/// Cost: every living particle is one of the 128 sprites a screen shows, shared with the game's own
/// sprites, Labels' glyph sprites and the GUI. Past 128, the farthest back are not drawn; the resource
/// monitor (F4 in the PC host) counts them. Moving them costs a few adds per particle a frame.
///
///     { "name": "Dust", "type": "Particles2D",
///       "props": { "texture": "effects/puff", "amount": 12, "lifetime": 0.6, "speed": 30, "spread": 30 } }
class Particles2D : public Sprite2D
{
    DL_NODE(Particles2D, Sprite2D)

public:
    static constexpr int MAX_PARTICLES = ParticleEmitter2D::MAX_PARTICLES;

    /// Whether new particles are born. Turning it on again after a one-shot emits another cycle;
    /// turning it off lets the living finish.
    bool emitting = true;
    /// Emits one cycle (one `lifetime`), then turns `emitting` off. For explosions and hits.
    bool oneShot = false;
    /// How many particles a cycle emits, which is also the most alive at once (1 to 64).
    /// @range 1 64
    int amount = 16;
    /// How long a particle lives, in seconds (rounded to whole frames). Also the length of a cycle.
    /// @range 0.05 10 0.05
    fx12 lifetime = 1;
    /// How much shorter a particle's life may be, as a fraction: 0, all live `lifetime`; 0.5, between
    /// half and all of it.
    /// @range 0 1 0.05
    fx12 lifetimeRandomness = 0;
    /// All of a cycle's particles are born at its start, instead of spread over it.
    bool explosive = false;
    /// Particles stay in the node's space and move with it (flames on a carried torch). Off: they stay
    /// where they were born (a dust trail behind a runner).
    bool localCoords = false;

    /// Where particles are born, around the node's position.
    EmissionShape2D emissionShape = EmissionShape2D::Point;
    /// The rectangle particles are born in, in pixels.
    /// @showIf emissionShape Rectangle
    Vector2 emissionRectSize{16, 16};
    /// The circle's radius particles are born in, in pixels.
    /// @showIf emissionShape Circle
    fx12 emissionRadius = 8;

    /// The direction particles fly at birth: degrees clockwise from the right (-90: up), turned with
    /// the node.
    int direction = -8192;
    /// How far a particle's direction may differ from `direction`, either side: 0 for a jet, 180 for
    /// every direction.
    int spread = 4096;
    /// Speed at birth, in pixels per second.
    /// @range 0 512 1
    fx12 speed = 60;
    /// How much slower a particle may start, as a fraction of `speed` (0 to 1).
    /// @range 0 1 0.05
    fx12 speedRandomness = 0;
    /// Acceleration of every particle, in pixels per second per second (0, 98 for a gentle fall).
    Vector2 gravity;
    /// The fraction of its velocity a particle loses each second (0: none; 3: slows quickly).
    /// @range 0 60 0.1
    fx12 drag = 0;

    /// Frames per second each particle steps through the texture's frames, looping. 0: the frames are
    /// played once over the particle's life (birth on the first, death on the last).
    /// @range 0 60 1
    fx12 frameRate = 0;
    /// Each particle starts on a random frame (variety from one strip of pebbles or sparks).
    bool randomFirstFrame = false;

    /// Emitted when the node stops emitting and its last particle dies: free the node here, or keep it
    /// for the next time.
    Signal<Particles2D &> finished;

    /// Removes every particle and, with `emitting`, starts a new cycle.
    void restart();
    /// Particles alive.
    int aliveCount() const { return emitter_.alive(); }
    /// Moves the particles on by one frame (1/60 s) and gives birth. The tree does this each frame, before
    /// `process()`; call it only to run the node outside a playing tree (the editor's preview does).
    void advance();

    // For the Renderer: the living particles, oldest first, and the frame each shows.
    const Particle2D *particles() const { return emitter_.particles(); }
    int particleFrame(const Particle2D &p) const;

protected:
    void engineEnterTree() override;
    void engineProcess() override
    {
        advance();
        if (emitting || emitter_.alive() > 0)
            idle_frames::requestFrame(); // particles move every frame
    }

private:
    ParticleSettings2D settings() const;

    ParticleEmitter2D emitter_;
    bool wasEmitting_ = false;
    bool hadParticles_ = false;
};
