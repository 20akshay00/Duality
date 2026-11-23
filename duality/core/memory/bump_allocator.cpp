#include "duality/core/memory/bump_allocator.h"

#include "duality/core/assert.h"

void *BumpAllocator::alloc(size_t size, size_t align)
{
    DL_ASSERT((align & (align - 1)) == 0,
              "BumpAllocator '%s': alignment %u is not a power of two", name_, unsigned(align));

    // Round the next free address up to a multiple of `align`.
    uintptr_t base = reinterpret_cast<uintptr_t>(memory_);
    uintptr_t start = (base + used_ + align - 1) & ~uintptr_t(align - 1);
    size_t newUsed = (start - base) + size;

    DL_ASSERT(newUsed <= capacity_,
              "BumpAllocator '%s' full:\nrequested %u B\n%u / %u B in use",
              name_, unsigned(size), unsigned(used_), unsigned(capacity_));

    used_ = newUsed;
    return reinterpret_cast<void *>(start);
}
