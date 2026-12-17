// FrameSafeAllocator: video memory books that never hand out what the shown frame still uses
// (G11, docs/engine-gaps-plan.md).
//
// Game code runs while the hardware still draws the last frame; present() commits the next one in
// VBlank. A run freed during the frame may still be pointed at by the shown OAM or map, so its
// blocks become free only after the next present() (presented()). A run allocated during the frame
// is shown by nothing yet: writes into it may go to VRAM at once (isFresh), and freeing it again
// in the same frame frees it at once.
//
// Used for sprite VRAM and the image tile pool, on the DS and in the PC host, so both run out at
// the same point.

#pragma once

#include "duality/core/memory/block_allocator.h"

#include <cstdint>

template <int Blocks>
class FrameSafeAllocator
{
public:
    // The lowest run of `count` free blocks: its first block, or -1. If there is none while frees
    // wait for present(), they are released first and *releasedWaiting set: the caller is about to
    // write where the shown frame may still point, and blanks that screen for the frame.
    int allocate(int count, bool *releasedWaiting = nullptr)
    {
        int first = books_.allocate(count);
        if (first < 0 && waitingCount_ > 0)
        {
            releaseWaiting();
            if (releasedWaiting)
                *releasedWaiting = true;
            first = books_.allocate(count);
        }
        if (first >= 0)
            for (int b = first; b < first + count; b++)
                setBit(fresh_, b);
        return first;
    }

    // Frees the run allocate() returned `first` for: at once if it was allocated this frame, else
    // after the next presented(). False if there is no such run (or it is already waiting).
    bool free(int first)
    {
        if (first < 0 || first >= Blocks || books_.runLength(first) == 0 || bit(waiting_, first))
            return false;
        if (bit(fresh_, first))
        {
            clearRun(fresh_, first);
            return books_.free(first);
        }
        setBit(waiting_, first);
        waitingCount_++;
        return true;
    }

    // Allocated since the last presented(): nothing on screen points at the block.
    bool isFresh(int block) const { return block >= 0 && block < Blocks && bit(fresh_, block); }
    bool isWaiting(int first) const { return first >= 0 && first < Blocks && bit(waiting_, first); }
    int waitingCount() const { return waitingCount_; }

    // The frame is committed (present(), in VBlank): the waiting runs are free, and what was
    // allocated is now on screen.
    void presented()
    {
        releaseWaiting();
        for (uint32_t &w : fresh_)
            w = 0;
    }

    // As BlockAllocator's. Waiting runs count as used.
    bool setLimit(int limit) { return books_.setLimit(limit); }
    int limit() const { return books_.limit(); }
    int used() const { return books_.used(); }
    int largestFree() const { return books_.largestFree(); }
    int runLength(int first) const { return books_.runLength(first); }
    const BlockAllocator<Blocks> &books() const { return books_; } // the resource monitor's view

private:
    static constexpr int WORDS = (Blocks + 31) / 32;

    static bool bit(const uint32_t *bits, int i) { return (bits[i >> 5] >> (i & 31)) & 1u; }
    static void setBit(uint32_t *bits, int i) { bits[i >> 5] |= 1u << (i & 31); }
    void clearRun(uint32_t *bits, int first)
    {
        for (int b = first; b < first + books_.runLength(first); b++)
            bits[b >> 5] &= ~(1u << (b & 31));
    }

    void releaseWaiting()
    {
        for (int w = 0; w < WORDS && waitingCount_ > 0; w++)
            for (int b = 0; waiting_[w] >> b; b++) // (a word with nothing waiting costs one test)
                if ((waiting_[w] >> b) & 1u)
                {
                    books_.free(w * 32 + b);
                    waitingCount_--;
                }
        for (uint32_t &w : waiting_)
            w = 0;
    }

    BlockAllocator<Blocks> books_;
    uint32_t waiting_[WORDS] = {}; // at a run's first block: freed, until presented()
    uint32_t fresh_[WORDS] = {};   // every block of runs allocated since presented()
    int waitingCount_ = 0;
};
