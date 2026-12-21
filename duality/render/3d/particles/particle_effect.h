// Named particle effects (3D-21): the generated effects.cpp makes one ParticleEffect per
// effects/NAME.effect.json (duality/asset_pipeline/models/effect_converter.h), a global that joins the list
// as it is constructed, as materials do. A layer is named "EFFECT/LAYER" ("fire/embers").
//
// The texture is named and found on first use: textures register themselves at start-up, in any order.

#pragma once

#include "duality/render/3d/particles/particle_layer.h"

#include <cstdint>

class Texture;

class ParticleEffect
{
public:
    ParticleEffect(const char *name, const ParticleLayerData *layers, int layerCount, const char *textureName);
    ParticleEffect(const ParticleEffect &) = delete;
    ParticleEffect &operator=(const ParticleEffect &) = delete;
    ~ParticleEffect();

    static const ParticleEffect *find(const char *name);
    // "EFFECT/LAYER": the layer and its effect; nullptr when either is unknown.
    static const ParticleLayerData *findLayer(const char *name, const ParticleEffect **effect = nullptr);
    static const ParticleEffect *first() { return first_; }
    const ParticleEffect *next() const { return next_; }

    const char *name() const { return name_; }
    int layerCount() const { return layerCount_; }
    const ParticleLayerData &layer(int i) const { return layers_[i]; }
    // The effect's texture (its frames are the layers' frames); nullptr when it names none or it's unknown.
    Texture *texture() const;

private:
    const char *name_;
    const ParticleLayerData *layers_;
    int layerCount_;
    const char *textureName_;
    ParticleEffect *next_ = nullptr;
    static ParticleEffect *first_;
};
