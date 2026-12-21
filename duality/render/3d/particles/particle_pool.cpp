#include "duality/render/3d/particles/particle_pool.h"

#include "duality/core/assert.h"

void ParticlePool::init(Particle *storage, int count)
{
    storage_ = storage;
    blocks_ = count / BLOCK;
    if (blocks_ > MAX_BLOCKS)
        blocks_ = MAX_BLOCKS;
    used_ = 0;
}

ParticlePool::Run ParticlePool::take(int wanted)
{
    if (wanted <= 0)
        return {};
    const int need = (wanted + BLOCK - 1) / BLOCK;
    int bestStart = 0, bestLength = 0;
    for (int b = 0; b < blocks_;)
    {
        if (used_ & (uint64_t(1) << b))
        {
            b++;
            continue;
        }
        int length = 0;
        while (b + length < blocks_ && !(used_ & (uint64_t(1) << (b + length))) && length < need)
            length++;
        if (length > bestLength)
        {
            bestStart = b;
            bestLength = length;
            if (length == need)
                break; // first fit
        }
        b += length;
    }
    for (int i = 0; i < bestLength; i++)
        used_ |= uint64_t(1) << (bestStart + i);
    if (bestLength == 0)
        return {};
    return {storage_ + bestStart * BLOCK, bestLength * BLOCK};
}

void ParticlePool::give(Run run)
{
    if (run.capacity == 0)
        return;
    const int start = int(run.particles - storage_) / BLOCK;
    DL_ASSERT(start >= 0 && start + run.capacity / BLOCK <= blocks_, "ParticlePool::give: not this pool's run");
    for (int i = 0; i < run.capacity / BLOCK; i++)
        used_ &= ~(uint64_t(1) << (start + i));
}

int ParticlePool::blocksInUse() const
{
    int n = 0;
    for (uint64_t u = used_; u; u &= u - 1)
        n++;
    return n;
}
