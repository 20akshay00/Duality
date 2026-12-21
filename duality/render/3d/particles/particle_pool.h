// The stage's particles (3D-21): one fixed array (`DL_PARTICLES`), handed out to emitters in runs of
// whole blocks of 32. No heap: a run is found first-fit in a bitmap of the blocks, and given back when
// the layer stops.
//
// A layer asks for what its rate and lifetime need (ParticleEmitter::capacityWanted). When no run is
// that long, it gets the longest run there is (perhaps none) and thins out: its births replace its
// oldest particles. So a scene with too many effects looks sparser rather than panicking; the resource
// monitor's particles row shows the pool's use.

#pragma once

#include "duality/render/3d/particles/particle_emitter.h"

#include <cstdint>

class ParticlePool
{
public:
    static constexpr int BLOCK = 32;
    static constexpr int MAX_BLOCKS = 64; // the bitmap's width: up to 2048 particles

    struct Run
    {
        Particle *particles = nullptr;
        int capacity = 0; // whole blocks x BLOCK
    };

    // `count` particles in `storage`; count / BLOCK blocks are handed out (the rest unused).
    void init(Particle *storage, int count);

    // A run of at least `wanted` particles, or the longest free one; capacity 0 when the pool is full.
    Run take(int wanted);
    void give(Run run);

    int blocks() const { return blocks_; }
    int blocksInUse() const;

private:
    Particle *storage_ = nullptr;
    int blocks_ = 0;
    uint64_t used_ = 0; // bit b: block b is taken
};
