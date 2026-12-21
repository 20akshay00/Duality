// SpanAllocator: byte ranges ("spans") in a region of `capacity` bytes, kept as a sorted table of
// at most MaxSpans taken spans. Books only: it never touches the memory it describes.
//
// Used for 3D texture memory and texture palette memory (platform/three_d/texture_memory.h), where a
// block-per-bit allocator (block_allocator.h) would cost too much RAM: 512 KB of textures in
// 8-byte steps is 65536 blocks, while a table of 256 spans is 2 KB. Allocation walks the gaps
// between taken spans, so its cost grows with the spans taken, not with the bytes.
//
//     SpanAllocator<256> memory(512 * 1024);
//     int at = memory.allocate(4096, 8);       // 4 KB at a multiple of 8, lowest first; -1 if none
//     memory.allocateAt(0x20000, 0x20000);     // that exact range (false if any of it is taken)
//     memory.free(at);                         // the span that starts there
//
// Full table or no gap large enough: -1 / false. Offsets and sizes are bytes, 0..capacity.

#pragma once

#include <cstdint>

template <int MaxSpans>
class SpanAllocator
{
public:
    struct Span
    {
        int32_t start = 0, size = 0;
        int32_t end() const { return start + size; }
    };

    explicit SpanAllocator(int32_t capacity = 0) : capacity_(capacity) {}

    // Empty again, over `capacity` bytes.
    void reset(int32_t capacity)
    {
        capacity_ = capacity;
        count_ = 0;
    }

    // The lowest start that is a multiple of `alignment` (a power of two) where `size` bytes are
    // free, within [low, high) (default: the whole region); taken and returned, or -1.
    int32_t allocate(int32_t size, int32_t alignment = 1, int32_t low = 0, int32_t high = -1)
    {
        const int32_t start = findFree(size, alignment, low, high);
        if (start >= 0)
            insert(start, size);
        return start;
    }

    // Like allocate, but only finds the start (nothing is taken).
    int32_t findFree(int32_t size, int32_t alignment = 1, int32_t low = 0, int32_t high = -1) const
    {
        if (high < 0 || high > capacity_)
            high = capacity_;
        if (size <= 0 || count_ == MaxSpans || low < 0)
            return -1;
        int32_t candidate = alignUp(low, alignment);
        for (int i = 0; i <= count_; i++)
        {
            const int32_t gapEnd = i < count_ ? spans_[i].start : capacity_;
            if (candidate + size <= gapEnd && candidate + size <= high)
                return candidate;
            if (gapEnd >= high)
                return -1;
            if (i < count_ && spans_[i].end() > candidate)
                candidate = alignUp(spans_[i].end(), alignment);
        }
        return -1;
    }

    // Takes exactly [start, start + size). False, and nothing taken, if any of it is taken or
    // outside the region, or the table is full.
    bool allocateAt(int32_t start, int32_t size)
    {
        if (!isFree(start, size) || count_ == MaxSpans)
            return false;
        insert(start, size);
        return true;
    }

    // Whether [start, start + size) is inside the region and free.
    bool isFree(int32_t start, int32_t size) const { return overlapEnd(start, size) == start && size > 0; }

    // Where [start, start + size) first becomes free again: `start` if all of it is free, else the
    // end of the last taken span overlapping it (callers searching for a free range jump there).
    // capacity() + 1 if the range leaves the region.
    int32_t overlapEnd(int32_t start, int32_t size) const
    {
        if (start < 0 || start + size > capacity_)
            return capacity_ + 1;
        int32_t end = start;
        for (int i = 0; i < count_ && spans_[i].start < start + size; i++)
            if (spans_[i].end() > start && spans_[i].end() > end)
                end = spans_[i].end();
        return end;
    }

    // Frees the span that starts at `start`. False if none does.
    bool free(int32_t start)
    {
        for (int i = 0; i < count_; i++)
            if (spans_[i].start == start)
            {
                for (int k = i + 1; k < count_; k++)
                    spans_[k - 1] = spans_[k];
                count_--;
                return true;
            }
        return false;
    }

    // Inspection (tests, the resource monitor).
    int32_t capacity() const { return capacity_; }
    int spanCount() const { return count_; }
    const Span &span(int i) const { return spans_[i]; } // sorted by start
    int32_t takenBytes() const
    {
        int32_t total = 0;
        for (int i = 0; i < count_; i++)
            total += spans_[i].size;
        return total;
    }
    // The longest free run (the largest allocation with alignment 1 that would succeed).
    int32_t largestFree() const
    {
        int32_t best = 0, from = 0;
        for (int i = 0; i <= count_; i++)
        {
            const int32_t to = i < count_ ? spans_[i].start : capacity_;
            best = to - from > best ? to - from : best;
            if (i < count_)
                from = spans_[i].end();
        }
        return best;
    }

private:
    static int32_t alignUp(int32_t value, int32_t alignment) { return (value + alignment - 1) & ~(alignment - 1); }

    void insert(int32_t start, int32_t size)
    {
        int i = count_;
        while (i > 0 && spans_[i - 1].start > start)
        {
            spans_[i] = spans_[i - 1];
            i--;
        }
        spans_[i] = Span{start, size};
        count_++;
    }

    int32_t capacity_;
    int count_ = 0;
    Span spans_[MaxSpans];
};
