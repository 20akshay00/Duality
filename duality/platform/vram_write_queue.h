// VramWriteQueue: rewrites of video memory the shown frame uses, copied in VBlank (G11,
// docs/engine-gaps-plan.md).
//
// A write into a run on screen (an image texture changed in place) can't go to VRAM at once: the
// hardware is still drawing from it, and the screen would show half of each. The platform queues it
// and present() copies the queue after the frame is committed. Each entry points at its source, so
// the source must stay unchanged until it is copied (an ImageTexture's own storage does).
//
// A later write to the same destination replaces the earlier one. present() copies at most a
// budget of bytes a VBlank; what is left is copied in the next (that change shows a frame late).
// Writes into a run that is freed are dropped (dropInside): nothing shows that run again.

#pragma once

#include <cstdint>

class VramWriteQueue
{
public:
    static constexpr int CAPACITY = 64;

    struct Write
    {
        uint8_t *to = nullptr;
        const uint8_t *from = nullptr;
        uint32_t bytes = 0;
    };

    // False if the queue is full (the caller panics: more in-place rewrites than a frame takes).
    bool add(uint8_t *to, const uint8_t *from, uint32_t bytes)
    {
        for (int i = 0; i < count_; i++)
            if (writes_[i].to == to)
            {
                writes_[i].from = from;
                writes_[i].bytes = bytes;
                return true;
            }
        if (count_ == CAPACITY)
            return false;
        writes_[count_++] = Write{to, from, bytes};
        return true;
    }

    // Forgets the writes whose destination starts in [begin, end).
    void dropInside(const uint8_t *begin, const uint8_t *end)
    {
        int kept = 0;
        for (int i = 0; i < count_; i++)
            if (writes_[i].to < begin || writes_[i].to >= end)
                writes_[kept++] = writes_[i];
        count_ = kept;
    }

    void clear() { count_ = 0; }
    int count() const { return count_; }
    const Write &operator[](int i) const { return writes_[i]; }

    // Copies writes in order, `copy(to, from, bytes)`, until the next would pass `budget` bytes
    // (the first is always copied, so a write larger than the budget still goes). Returns the
    // bytes copied; the rest stay queued.
    template <typename Copy>
    uint32_t copyWithin(uint32_t budget, Copy copy)
    {
        uint32_t done = 0;
        int i = 0;
        for (; i < count_; i++)
        {
            if (i > 0 && done + writes_[i].bytes > budget)
                break;
            copy(writes_[i].to, writes_[i].from, writes_[i].bytes);
            done += writes_[i].bytes;
        }
        for (int j = i; j < count_; j++)
            writes_[j - i] = writes_[j];
        count_ -= i;
        return done;
    }

private:
    Write writes_[CAPACITY];
    int count_ = 0;
};
