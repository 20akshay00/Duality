#include "duality/render/3d/particles/particle_effect.h"

#include "duality/render/textures/texture.h"

#include <cstring>

ParticleEffect *ParticleEffect::first_ = nullptr; // constant-initialised: safe from other globals' constructors

ParticleEffect::ParticleEffect(const char *name, const ParticleLayerData *layers, int layerCount,
                               const char *textureName)
    : name_(name), layers_(layers), layerCount_(layerCount), textureName_(textureName), next_(first_)
{
    first_ = this;
}

ParticleEffect::~ParticleEffect()
{
    for (ParticleEffect **p = &first_; *p; p = &(*p)->next_)
        if (*p == this)
        {
            *p = next_;
            return;
        }
}

const ParticleEffect *ParticleEffect::find(const char *name)
{
    if (!name)
        return nullptr;
    for (const ParticleEffect *e = first_; e; e = e->next_)
        if (std::strcmp(e->name_, name) == 0)
            return e;
    return nullptr;
}

const ParticleLayerData *ParticleEffect::findLayer(const char *name, const ParticleEffect **effect)
{
    const char *slash = name ? std::strrchr(name, '/') : nullptr;
    if (!slash)
        return nullptr;
    const size_t effectLength = size_t(slash - name);
    for (const ParticleEffect *e = first_; e; e = e->next_)
        if (std::strlen(e->name_) == effectLength && std::strncmp(e->name_, name, effectLength) == 0)
            for (int i = 0; i < e->layerCount_; i++)
                if (std::strcmp(e->layers_[i].name, slash + 1) == 0)
                {
                    if (effect)
                        *effect = e;
                    return &e->layers_[i];
                }
    return nullptr;
}

Texture *ParticleEffect::texture() const { return textureName_ && *textureName_ ? Texture::find(textureName_) : nullptr; }
