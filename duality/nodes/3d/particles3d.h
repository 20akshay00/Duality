// Particles3D (3D-21): up to 4 particle layers, each a ParticleEmitter drawing its particles from the
// stage's ParticlePool. The 3D renderer (nodes/servers/renderer_3d.cpp) draws a visible one's layers among the
// translucent meshes, farthest first, by the node's origin (render/3d/particles/particle_quads.h).
//
// A layer takes its room from the pool when it starts (in the tree) and gives it back when it is replaced
// or the node leaves. It moves in engineProcess, before the game's process(): births are placed by the
// global transform of the frame before, as every Node3D's is inside process().

#pragma once

#include "duality/core/color.h"
#include "duality/nodes/3d/node3d.h"
#include "duality/nodes/object/signal.h"
#include "duality/render/3d/particles/particle_effect.h"
#include "duality/render/3d/particles/particle_emitter.h"
#include "duality/render/3d/particles/particle_pool.h"

class Texture;

/// Sparks, smoke, flames, magic: many small pictures that are born, fly and fade.
///
/// Its look comes from effect files, `effects/NAME.effect.json`, each holding layers (embers, smoke,
/// a ring of frost). Name an `effect` to use all its layers, or combine layers of any effects from code,
/// up to 4, and adjust each:
///
///     particles->setLayer(0, "fire/embers");
///     particles->setLayer(1, "water/droplets");
///     particles->setLayerTint(1, Color::rgb(31, 31, 31)); // steam: the droplets whitened
///     particles->setLayerSpeedScale(1, 0.5);
///
/// The stage holds 384 particles for every Particles3D together (`DL_PARTICLES` in the Makefile
/// changes it). A layer takes the room its rate and lifetime need; when there isn't enough, it gets
/// less and its newest particles replace its oldest, so it looks thinner. The resource monitor (F4)
/// shows how many are in use.
///
/// Each particle is one square: drawing costs about 16 words of the frame's 3D list (8192 words for all
/// sprites drawn as quads and particles) and one of the 2048 polygons the DS draws a frame.
///
///     { "name": "Sparks", "type": "Particles3D", "props": { "effect": "fire", "oneShot": true } }
class Particles3D : public Node3D
{
    DL_NODE(Particles3D, Node3D)

public:
    static constexpr int MAX_LAYERS = 4;

    /// An effect from effects/ ("fire" for effects/fire.effect.json): its layers, in its order, replace
    /// the node's when it enters the tree. Empty: the layers come from `setLayer()`.
    const char *effect = nullptr;
    /// Whether new particles are born. Turning it on again after a one-shot fires its bursts again;
    /// turning it off lets the living finish.
    bool emitting = true;
    /// Emits once, then turns `emitting` off: bursts are born at the start and steady rates run for one
    /// lifetime (the longest of the layers'). For explosions and hits. `finished` follows when the last
    /// particle dies.
    bool oneShot = false;
    /// Particles move with the node: they are kept in its space, so a torch carried around keeps its
    /// flames on it. Off: they stay where they were born, in the world (smoke trails).
    bool localCoords = false;
    /// Emitted when the node stops emitting and its last particle dies: free the node here, or keep it
    /// for the next time.
    Signal<Particles3D &> finished;

    /// Uses the layer named "EFFECT/LAYER" ("fire/embers") in slot `index` (0 .. 3), starting it empty.
    /// nullptr clears the slot. False (the slot cleared) when no effect has that layer.
    bool setLayer(int index, const char *layer);
    /// Multiplies layer `index`'s colours (white: as made), also for the particles already alive.
    void setLayerTint(int index, Color tint);
    /// Scales layer `index`'s birth speeds (1: as made), for particles born from now on.
    void setLayerSpeedScale(int index, fx12 scale);
    /// Scales layer `index`'s rate and burst (1: as made). Room in the stage is taken for the scale when
    /// the layer is set: raising it later thins the layer out instead.
    void setLayerEmissionScale(int index, fx12 scale);
    /// Removes every particle and, with `emitting`, starts again (bursts too).
    void restart();
    /// Particles alive in all its layers.
    int aliveCount() const;

    // For the renderer: the layers (slots with nothing set have no data()). Writable from a const node:
    // the renderer reads the tree as const, and drawing a layer writes its particles' scratch byte.
    ParticleEmitter &layer(int index) const { return layers_[index].emitter; }
    const Texture *layerTexture(int index) const { return layers_[index].texture; }
    // Whether any layer is translucent (then it is drawn among the translucent meshes).
    bool translucent() const;

protected:
    void engineEnterTree() override;
    void engineExitTree() override;
    void engineProcess() override;

private:
    struct Layer
    {
        const ParticleLayerData *data = nullptr;
        Texture *texture = nullptr; // its quad form acquired while in the tree
        ParticlePool::Run run;
        ParticleEmitter emitter;
    };
    void startLayer(int index);
    void stopLayer(int index);

    mutable Layer layers_[MAX_LAYERS];
    ParticlePool *pool_ = nullptr;
    bool wasEmitting_ = false;
    int oneShotFramesLeft_ = 0; // a one-shot's steady rates still running
    bool hadParticles_ = false;
};
