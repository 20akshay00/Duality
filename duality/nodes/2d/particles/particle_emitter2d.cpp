#include "duality/nodes/2d/particles/particle_emitter2d.h"

#include "duality/core/math/scalar/scalar.h"
#include "duality/core/math/scalar/trig.h"

#include <algorithm>

int ParticleEmitter2D::lifetimeFrames(fx12 lifetime)
{
    return std::max(1, (lifetime * 60).roundToInt());
}

int ParticleEmitter2D::frameOf(const Particle2D &p, int frameCount, fx12 frameRate)
{
    const int count = std::max(1, frameCount);
    int f = p.frameClock.toInt();
    if (frameRate == 0)
        f += int((p.age * uint32_t(count)) >> 16); // through the frames once over the lifetime
    while (f >= count)
        f -= count;
    return f < 0 ? 0 : f;
}

bool ParticleEmitter2D::step(const ParticleSettings2D &s, const Transform2D &spawnFrom, bool emitting)
{
    // Per-frame steps, once: gravity / 60^2, drag as a factor, frames / 60.
    const Vector2 gravityStep{s.gravity.x / 3600, s.gravity.y / 3600};
    const fx12 dragFactor = fx12(1) - std::clamp(s.drag, fx12(0), fx12(60)) / 60;
    const fx12 frameStep = s.frameRate / 60;
    const int count = std::max(1, s.frameCount);

    // Move and age the living; the dead are compacted out in the same pass, keeping oldest first.
    int kept = 0;
    for (int i = 0; i < alive_; i++)
    {
        Particle2D p = particles_[i];
        p.age += p.ageStep;
        if (p.age >= 65536)
            continue;
        p.velocity = {p.velocity.x + gravityStep.x, p.velocity.y + gravityStep.y};
        if (s.drag != 0)
            p.velocity = {p.velocity.x * dragFactor, p.velocity.y * dragFactor};
        p.position = {p.position.x + p.velocity.x, p.position.y + p.velocity.y};
        if (frameStep != 0)
        {
            p.frameClock += frameStep;
            if (p.frameClock >= fx12(count))
                p.frameClock -= fx12(count);
        }
        particles_[kept++] = p;
    }
    alive_ = kept;

    if (!emitting)
        return false;
    const int amount = std::clamp(s.amount, 1, MAX_PARTICLES);
    const int lifeFrames = lifetimeFrames(s.lifetime);
    int births;
    if (s.explosive)
        births = cycleFrame_ == 0 ? amount : 0;
    else
    {
        // amount per lifetime: one division per node per frame.
        emissionCarry_ += (amount << 12) / lifeFrames;
        births = emissionCarry_ >> 12;
        emissionCarry_ &= 0xFFF;
        if (cycleFrame_ == 0 && births == 0)
            births = 1; // a cycle starts with a particle, so a slow one doesn't wait a frame per 1/amount
    }
    for (int b = 0; b < births && alive_ < amount; b++)
        spawn(particles_[alive_++], s, spawnFrom, lifeFrames);
    if (++cycleFrame_ < lifeFrames)
        return false;
    cycleFrame_ = 0;
    return true;
}

void ParticleEmitter2D::spawn(Particle2D &p, const ParticleSettings2D &s, const Transform2D &spawnFrom, int lifeFrames)
{
    Vector2 local;
    switch (s.shape)
    {
    case EmissionShape2D::Point:
        break;
    case EmissionShape2D::Rectangle:
    {
        const fx12 hw = s.rectSize.x / 2, hh = s.rectSize.y / 2;
        local = {hw > 0 ? random_.fx(-hw, hw) : fx12(0), hh > 0 ? random_.fx(-hh, hh) : fx12(0)};
        break;
    }
    case EmissionShape2D::Circle:
        if (s.radius > 0)
        {
            // Uniform over the disc's area: the distance goes as the square root of a uniform number.
            const fx12 r = s.radius * sqrtFx(random_.fx(0, 1));
            const int a = random_.range(0, 32768);
            local = {cosFx(a) * r, sinFx(a) * r};
        }
        break;
    }

    const int spread = std::clamp(s.spread, 0, 16384);
    const int angle = s.direction + (spread > 0 ? random_.range(-spread, spread + 1) : 0);
    fx12 speed = s.speed;
    if (s.speedRandomness > 0)
        speed = speed * (fx12(1) - random_.fx(0, 1) * std::min(s.speedRandomness, fx12(1)));
    speed = speed / 60;
    const Vector2 v{cosFx(angle) * speed, sinFx(angle) * speed};

    int frames = lifeFrames;
    if (s.lifetimeRandomness > 0)
        frames = std::max(1, (fx12(frames) * (fx12(1) - random_.fx(0, 1) * std::min(s.lifetimeRandomness, fx12(1))))
                                 .roundToInt());
    p.position = spawnFrom * local;
    p.velocity = spawnFrom.applyBasis(v);
    p.age = 0;
    p.ageStep = (65536u + uint32_t(frames) - 1) / uint32_t(frames); // dies on its last frame, not one after
    const int count = std::max(1, s.frameCount);
    p.frameClock = fx12(s.randomFirstFrame && count > 1 ? random_.range(0, count) : 0);
}
