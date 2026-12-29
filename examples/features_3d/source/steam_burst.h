// Steam made from two other effects' layers at run time (scenes/sparks.scene.json): water's droplets and
// fire's smoke, the droplets slowed and the smoke tinted a cold blue-white. The effect files stay as they are; a spell made of an
// element and a form would be put together the same way.

#pragma once

#include "repeating_particles.h"

/// A burst of steam, combined from the water and fire effects, repeating.
class SteamBurst : public RepeatingParticles
{
    DL_NODE(SteamBurst, RepeatingParticles)

public:
    void ready() override
    {
        RepeatingParticles::ready();
        setLayer(0, "water/droplets");
        setLayerSpeedScale(0, fx12(1) / 2);
        setLayer(1, "fire/smoke");
        setLayerTint(1, Color::rgb(26, 29, 31)); // a tint multiplies: the light grey smoke turns blue-white
    }
};
