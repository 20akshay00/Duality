#include "duality/nodes/2d/particles/particles2d.h"

#include "duality/render/textures/texture.h"

DL_TYPE(Particles2D,
        DL_FIELD(emitting),
        DL_FIELD(oneShot),
        DL_FIELD(amount),
        DL_FIELD(lifetime),
        DL_FIELD(lifetimeRandomness),
        DL_FIELD(explosive),
        DL_FIELD(localCoords),
        DL_FIELD(emissionShape),
        DL_FIELD(emissionRectSize),
        DL_FIELD(emissionRadius),
        DL_ANGLE(direction),
        DL_ANGLE(spread),
        DL_FIELD(speed),
        DL_FIELD(speedRandomness),
        DL_FIELD(gravity),
        DL_FIELD(drag),
        DL_FIELD(frameRate),
        DL_FIELD(randomFirstFrame),
        DL_SIGNAL(finished),
        DL_METHOD(restart));

ParticleSettings2D Particles2D::settings() const
{
    ParticleSettings2D s;
    s.amount = amount;
    s.lifetime = lifetime;
    s.lifetimeRandomness = lifetimeRandomness;
    s.explosive = explosive;
    s.shape = emissionShape;
    s.rectSize = emissionRectSize;
    s.radius = emissionRadius;
    s.direction = direction;
    s.spread = spread;
    s.speed = speed;
    s.speedRandomness = speedRandomness;
    s.gravity = gravity;
    s.drag = drag;
    s.frameCount = texture() ? texture()->frameCount() : 1;
    s.frameRate = frameRate;
    s.randomFirstFrame = randomFirstFrame;
    return s;
}

int Particles2D::particleFrame(const Particle2D &p) const
{
    return ParticleEmitter2D::frameOf(p, texture() ? texture()->frameCount() : 1, frameRate);
}

void Particles2D::restart()
{
    emitter_.clear();
    emitter_.restartCycle();
    hadParticles_ = false;
}

void Particles2D::engineEnterTree()
{
    Sprite2D::engineEnterTree();
    restart(); // a node re-added starts empty, with a fresh cycle (an explosion scene reused)
    wasEmitting_ = emitting;
}

void Particles2D::advance()
{
    if (emitting && !wasEmitting_)
        emitter_.restartCycle(); // turned on again: a new cycle (a one-shot fires again)
    const Transform2D spawnFrom = localCoords ? Transform2D{} : globalTransform();
    const bool cycleEnded = emitter_.step(settings(), spawnFrom, emitting);
    if (cycleEnded && oneShot)
        emitting = false;
    wasEmitting_ = emitting;

    if (emitter_.alive() > 0)
        hadParticles_ = true;
    else if (hadParticles_ && !emitting)
    {
        hadParticles_ = false;
        finished.emit(*this);
    }
}
