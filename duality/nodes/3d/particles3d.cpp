#include "duality/nodes/3d/particles3d.h"
#include "duality/nodes/tree/idle_frames.h"

#include "duality/core/debug.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/render/textures/texture.h"

#include <algorithm>

DL_TYPE(Particles3D,
        DL_FIELD(effect),
        DL_FIELD(emitting),
        DL_FIELD(oneShot),
        DL_FIELD(localCoords),
        DL_SIGNAL(finished));

namespace {
uint32_t nextSeed = 1; // each layer started gets its own sequence; the same each run
} // namespace

bool Particles3D::setLayer(int index, const char *name)
{
    if (index < 0 || index >= MAX_LAYERS)
        return false;
    const ParticleEffect *effectOf = nullptr;
    const ParticleLayerData *data = name ? ParticleEffect::findLayer(name, &effectOf) : nullptr;
    if (name && !data)
        debug::log("Particles3D %s: no particle layer \"%s\" (effects/EFFECT.effect.json, layer NAME)",
                   this->name(), name);
    stopLayer(index);
    layers_[index].data = data;
    layers_[index].texture = effectOf ? effectOf->texture() : nullptr;
    layers_[index].emitter.overrides = {};
    if (pool_)
        startLayer(index);
    return data != nullptr || !name;
}

void Particles3D::setLayerTint(int index, Color tint)
{
    if (index >= 0 && index < MAX_LAYERS)
        layers_[index].emitter.overrides.tint = uint16_t(tint.value & 0x7FFF);
}

void Particles3D::setLayerSpeedScale(int index, fx12 scale)
{
    if (index >= 0 && index < MAX_LAYERS)
        layers_[index].emitter.overrides.speedScale = scale;
}

void Particles3D::setLayerEmissionScale(int index, fx12 scale)
{
    if (index >= 0 && index < MAX_LAYERS)
        layers_[index].emitter.overrides.emissionScale = scale;
}

void Particles3D::restart()
{
    for (Layer &l : layers_)
    {
        l.emitter.clear();
        l.emitter.restart();
    }
    hadParticles_ = false;
    wasEmitting_ = false; // a rising edge: bursts again
}

int Particles3D::aliveCount() const
{
    int n = 0;
    for (const Layer &l : layers_)
        n += l.emitter.data() ? l.emitter.alive() : 0;
    return n;
}

bool Particles3D::translucent() const
{
    for (const Layer &l : layers_)
        if (l.emitter.data() && l.emitter.data()->blend == ParticleBlend::Translucent)
            return true;
    return false;
}

// Takes the layer's room from the pool and its texture's quad form (the node is in the tree).
void Particles3D::startLayer(int index)
{
    Layer &l = layers_[index];
    if (!l.data)
        return;
    const ParticleEmitter::Overrides overrides = l.emitter.overrides;
    l.run = pool_->take(ParticleEmitter::capacityWanted(*l.data, overrides.emissionScale));
    l.emitter.start(l.data, l.run.particles, l.run.capacity, nextSeed++);
    l.emitter.overrides = overrides;
    if (l.texture)
        l.texture->acquireQuad();
}

void Particles3D::stopLayer(int index)
{
    Layer &l = layers_[index];
    if (pool_)
    {
        pool_->give(l.run);
        if (l.texture && l.emitter.data())
            l.texture->releaseQuad();
    }
    l.run = {};
    l.emitter.stop();
}

void Particles3D::engineEnterTree()
{
    Node3D::engineEnterTree();
    if (effect && *effect)
    {
        const ParticleEffect *e = ParticleEffect::find(effect);
        // Not in editor mode: the build loads scenes that way to bake navigation, without the effects.
        if (!e && !(tree() && tree()->editorMode()))
            debug::log("Particles3D %s: no particle effect \"%s\" (effects/%s.effect.json)", name(), effect, effect);
        for (int i = 0; i < MAX_LAYERS; i++)
        {
            layers_[i].data = e && i < e->layerCount() ? &e->layer(i) : nullptr;
            layers_[i].texture = e ? e->texture() : nullptr;
        }
    }
    pool_ = tree() ? tree()->particlePool() : nullptr;
    if (pool_)
        for (int i = 0; i < MAX_LAYERS; i++)
            startLayer(i);
    wasEmitting_ = false;
    hadParticles_ = false;
}

void Particles3D::engineExitTree()
{
    for (int i = 0; i < MAX_LAYERS; i++)
        stopLayer(i);
    pool_ = nullptr;
    Node3D::engineExitTree();
}

void Particles3D::engineProcess()
{
    Node3D::engineProcess();
    const bool rising = emitting && !wasEmitting_;
    const Transform3D spawnFrom = localCoords ? Transform3D{} : globalTransform();
    int alive = 0;
    if (rising)
        oneShotFramesLeft_ = 1;
    for (Layer &l : layers_)
    {
        const ParticleLayerData *d = l.emitter.data();
        if (!d)
            continue;
        if (rising)
        {
            l.emitter.restart();
            if (d->rate > 0) // a steady rate runs for one lifetime
                oneShotFramesLeft_ = std::max(oneShotFramesLeft_, (d->lifetime * 60).roundToInt());
        }
        l.emitter.step(spawnFrom, emitting);
        alive += l.emitter.alive();
    }
    wasEmitting_ = emitting;
    if (emitting || alive > 0)
        idle_frames::requestFrame(); // particles move every frame
    if (emitting && oneShot && --oneShotFramesLeft_ <= 0)
        emitting = false;
    if (alive > 0)
        hadParticles_ = true;
    else if (hadParticles_ && !emitting)
    {
        hadParticles_ = false;
        finished.emit(*this);
    }
}
