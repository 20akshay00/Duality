#include "duality/core/math/scalar/intrinsics.h"
DL_ARM_FILE // per particle: steps and spawns, 64-bit products

#include "duality/render/3d/particles/particle_emitter.h"

#include "duality/core/math/scalar/trig.h"

namespace {

constexpr int FRAMES_PER_SECOND = 60;

// x / 60, for a per-second rate turned into a per-frame step: 4369 / 2^18 is 1/60 within 0.002%, where
// fx12's own 1/60 (68 / 4096) is 0.4% short. A multiply and a shift instead of a division.
constexpr fx12 perFrame(fx12 x) { return fx12::fromRaw(int32_t((int64_t(x.raw()) * 4369 + (1 << 17)) >> 18)); }
constexpr Vector3 perFrame(Vector3 v) { return {perFrame(v.x), perFrame(v.y), perFrame(v.z)}; }

// sqrt of a value in [0, 1].
fx12 sqrtUnit(fx12 x) { return fx12::fromRaw(int32_t(hw::sqrt64(uint64_t(x.raw()) << 12))); }

} // namespace

void ParticleEmitter::start(const ParticleLayerData *data, Particle *storage, int capacity, uint32_t seed)
{
    data_ = data;
    particles_ = storage;
    capacity_ = storage ? capacity : 0;
    alive_ = 0;
    emissionCarry_ = 0;
    burstDone_ = false;
    random_.reseed(seed);
    if (!data)
        return;

    gravityStep_ = perFrame(data->gravity);
    dragFactor_ = fx12(1) - perFrame(data->drag);
    if (dragFactor_ < 0)
        dragFactor_ = 0;
    axis_ = data->direction == Vector3::ZERO ? Vector3::UP : data->direction.normalized();
    const Vector3 helper = axis_.y.raw() > 3686 || axis_.y.raw() < -3686 ? Vector3::RIGHT : Vector3::UP; // |y| > 0.9
    across1_ = helper.cross(axis_).normalized();
    across2_ = axis_.cross(across1_);
    cosSpread_ = cosFx(data->spread);
}

int ParticleEmitter::capacityWanted(const ParticleLayerData &d, fx12 emissionScale)
{
    const int burst = (fx12(int(d.burst)) * emissionScale).roundToInt();
    // rate x the longest lifetime, rounded up, plus one for the frame a particle dies on.
    const int64_t steady = int64_t((d.rate * emissionScale).raw()) * (d.lifetime + d.lifetimeSpread).raw();
    const int fromRate = d.rate > 0 ? int((steady + (int64_t(1) << 24) - 1) >> 24) + 1 : 0;
    const int wanted = burst + fromRate;
    return wanted > 2048 ? 2048 : wanted;
}

void ParticleEmitter::step(const Transform3D &spawnFrom, bool emitting)
{
    if (!data_)
        return;
    const ParticleLayerData &d = *data_;

    // Move and age the living, packing them to the front in the same order.
    const bool drag = dragFactor_ != fx12(1);
    int kept = 0;
    for (int i = 0; i < alive_; i++)
    {
        Particle p = particles_[i];
        const uint32_t age = uint32_t(p.age) + p.ageStep;
        if (age > 0xFFFF)
            continue;
        p.age = uint16_t(age);
        if (p.ticks != 0xFFFF)
            p.ticks++;
        p.velocity += gravityStep_;
        if (drag)
            p.velocity *= dragFactor_;
        p.position += perFrame(p.velocity);
        particles_[kept++] = p;
    }
    alive_ = kept;

    if (!emitting || capacity_ == 0)
        return;
    int births = 0;
    if (d.burst > 0 && !burstDone_)
    {
        births += (fx12(int(d.burst)) * overrides.emissionScale).roundToInt();
        burstDone_ = true;
    }
    if (d.rate > 0)
    {
        // Counted in 1/(4096 x 60) of a particle, so a rate's fraction isn't lost frame after frame.
        constexpr int ONE_PARTICLE = 4096 * FRAMES_PER_SECOND;
        emissionCarry_ += (d.rate * overrides.emissionScale).raw();
        births += emissionCarry_ / ONE_PARTICLE;
        emissionCarry_ %= ONE_PARTICLE;
    }
    if (births <= 0)
        return;
    if (births > capacity_)
        births = capacity_;

    // Full: the oldest make room.
    const int excess = alive_ + births - capacity_;
    if (excess > 0)
    {
        for (int i = excess; i < alive_; i++)
            particles_[i - excess] = particles_[i];
        alive_ -= excess;
    }
    for (int i = 0; i < births; i++)
        spawn(particles_[alive_++], spawnFrom);
}

Vector3 ParticleEmitter::randomDirection()
{
    if (data_->spread == 0)
        return axis_;
    // Uniform over the cone's cap: cos(theta) uniform between cos(spread) and 1.
    const fx12 c = fx12(1) - random_.fx(0, 1) * (fx12(1) - cosSpread_);
    const fx12 s = sqrtUnit(fx12(1) - c * c);
    const int phi = random_.range(0, 32768);
    return axis_ * c + (across1_ * cosFx(phi) + across2_ * sinFx(phi)) * s;
}

void ParticleEmitter::spawn(Particle &p, const Transform3D &spawnFrom)
{
    const ParticleLayerData &d = *data_;
    Vector3 local = Vector3::ZERO;
    switch (d.shape)
    {
    case ParticleShape::Point:
        break;
    case ParticleShape::Sphere:
    {
        // A point in the cube, kept when inside the ball (52% of tries); 8 tries, then the last.
        for (int tries = 0; tries < 8; tries++)
        {
            local = {random_.fx(-1, 1), random_.fx(-1, 1), random_.fx(-1, 1)};
            if (local.rawDot(local) <= (int64_t(1) << 24))
                break;
        }
        if (d.surfaceOnly)
            local = local == Vector3::ZERO ? Vector3::UP : local.normalized();
        local *= d.radius;
        break;
    }
    case ParticleShape::Ring:
    {
        const int angle = random_.range(0, 32768);
        // sqrt: uniform over the disc's area, not crowded at its centre.
        const fx12 r = d.surfaceOnly ? d.radius : d.radius * sqrtUnit(random_.fx(0, 1));
        local = {cosFx(angle) * r, 0, sinFx(angle) * r};
        break;
    }
    case ParticleShape::Line:
        local = d.lineEnd * random_.fx(0, 1);
        break;
    }

    fx12 speed = d.speed;
    if (d.speedSpread > 0)
        speed += random_.fx(-d.speedSpread, d.speedSpread);
    Vector3 velocity = randomDirection() * speed;
    if (d.radialSpeed != 0 && local != Vector3::ZERO)
        velocity += local.normalized() * d.radialSpeed;
    velocity *= overrides.speedScale;

    fx12 lifetime = d.lifetime;
    if (d.lifetimeSpread > 0)
        lifetime += random_.fx(-d.lifetimeSpread, d.lifetimeSpread);
    const int32_t lifeRaw = lifetime.raw() < 69 ? 69 : lifetime.raw(); // at least one frame
    const int32_t step = int32_t((int64_t(65536) * 4096) / (int64_t(lifeRaw) * FRAMES_PER_SECOND));

    p.position = spawnFrom * local;
    p.velocity = spawnFrom.applyBasis(velocity);
    p.age = 0;
    p.ageStep = uint16_t(step > 0xFFFF ? 0xFFFF : step < 1 ? 1 : step);
    p.ticks = 0;
    p.frame = uint8_t(d.randomFirstFrame && d.frameCount > 1 ? random_.range(0, d.frameCount) : 0);
}

uint16_t ParticleEmitter::colourOf(const Particle &p) const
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

int ParticleEmitter::frameOf(const Particle &p) const
{
    const int count = data_->frameCount;
    if (count <= 1)
        return 0;
    int advanced;
    if (data_->frameRate == 0)
        advanced = int((uint32_t(p.age) * uint32_t(count)) >> 16); // once over the lifetime
    else
        // ticks x rate / 60, rounded down; 4370 (not 4369) errs high, so a whole frame isn't floored a step short
        advanced = int((int64_t(p.ticks) * data_->frameRate.raw() * 4370) >> 30);
    return (p.frame + advanced) % count;
}
