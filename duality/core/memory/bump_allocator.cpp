#include "duality/core/memory/bump_allocator.h"

#include "duality/core/assert.h"

void *BumpAllocator::alloc(size_t size, size_t align)
{
    DL_ASSERT((align & (align - 1)) == 0,
              "BumpAllocator '%s': alignment %u is not a power of two", name_, unsigned(align));

    const uintptr_t base = reinterpret_cast<uintptr_t>(memory_);
    const size_t partnerUsed = partner_ ? partner_->used_ : 0;
    size_t newUsed;
    uintptr_t start;
    if (!fromEnd_)
    {
        // Round the next free address up to a multiple of `align`.
        start = (base + used_ + align - 1) & ~uintptr_t(align - 1);
        newUsed = (start - base) + size;
    }
    else
    {
        // Downwards from the end: the object ends where the last one began, its start
        // rounded down to a multiple of `align`.
        const uintptr_t end = base + capacity_ - used_;
        start = size <= end - base ? (end - size) & ~uintptr_t(align - 1) : base - 1; // too big: fails below
        newUsed = start < base ? capacity_ + 1 : base + capacity_ - start;
    }

    if (partner_)
        DL_ASSERT(newUsed + partnerUsed <= capacity_,
                  "BumpAllocator '%s' full:\nrequested %u B\n%u B in use here, %u B by '%s',\nof %u B shared",
                  name_, unsigned(size), unsigned(used_), unsigned(partnerUsed), partner_->name_, unsigned(capacity_));
    else
        DL_ASSERT(newUsed <= capacity_, "BumpAllocator '%s' full:\nrequested %u B\n%u / %u B in use", name_,
                  unsigned(size), unsigned(used_), unsigned(capacity_));

    used_ = newUsed;
    return reinterpret_cast<void *>(start);
}

void BumpAllocator::shareBlock(BumpAllocator &low, BumpAllocator &high)
{
    DL_ASSERT(low.memory_ == high.memory_ && low.capacity_ == high.capacity_,
              "BumpAllocator::shareBlock: '%s' and '%s' aren't over the same block", low.name_, high.name_);
    DL_ASSERT(low.used_ == 0 && high.used_ == 0, "BumpAllocator::shareBlock: '%s' or '%s' is in use", low.name_,
              high.name_);
    low.partner_ = &high;
    high.partner_ = &low;
    high.fromEnd_ = true;
}
