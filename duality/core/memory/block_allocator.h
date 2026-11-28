// BlockAllocator: runs of fixed-size blocks, first fit.
//
// Used for sprite VRAM on both platforms (display_state.h: 1024 blocks of 128 B
// per screen), so "VRAM full" happens at the same point on the PC as on the DS.
// It only keeps the books: which blocks are taken, and how long each run is.
//
//     BlockAllocator<1024> vram;
//     int first = vram.allocate(4);  // 4 blocks in a row, or -1 if there's no such run
//     vram.free(first);              // the whole run again

#pragma once

#include <cstdint>

template <int Blocks>
class BlockAllocator
{
public:
    // The lowest run of `count` free blocks: its first block, or -1.
    int allocate(int count)
    {
        if (count <= 0 || count > limit_)
            return -1;
        for (int start = 0; start + count <= limit_; start++)
        {
            int run = 0;
            while (run < count && !used_[start + run])
                run++;
            if (run == count)
            {
                for (int i = 0; i < count; i++)
                    used_[start + i] = 1;
                runLength_[start] = uint16_t(count);
                return start;
            }
            start += run; // skip past the used block that ended the run
        }
        return -1;
    }

    // Frees the run that allocate() returned `first` for. False if there's none.
    bool free(int first)
    {
        if (first < 0 || first >= Blocks || runLength_[first] == 0)
            return false;
        for (int i = 0; i < runLength_[first]; i++)
            used_[first + i] = 0;
        runLength_[first] = 0;
        return true;
    }

    // Allocate only below block `limit` from now on (Blocks: all again). False, and no change,
    // if a block at or past it is taken. (Display capture lends half of the top screen's
    // sprite VRAM: platform.h, the echo.)
    bool setLimit(int limit)
    {
        for (int b = limit; b < Blocks; b++)
            if (used_[b])
                return false;
        limit_ = limit;
        return true;
    }
    int limit() const { return limit_; }

    // Inspection (the PC host's resource monitor): is a block taken, and the length
    // of the run allocated at `first` (0 if no run starts there).
    bool isUsed(int block) const { return used_[block] != 0; }
    int runLength(int first) const { return runLength_[first]; }

    // The longest run of free blocks: the largest allocation that would succeed.
    int largestFree() const
    {
        int best = 0, run = 0;
        for (uint8_t u : used_)
        {
            run = u ? 0 : run + 1;
            best = run > best ? run : best;
        }
        return best;
    }

    int used() const
    {
        int n = 0;
        for (uint8_t u : used_)
            n += u;
        return n;
    }

private:
    int limit_ = Blocks;
    uint8_t used_[Blocks] = {};
    uint16_t runLength_[Blocks] = {}; // at a run's first block: its length
};
