// Tests for core/memory.

#include "duality/core/memory/bump_allocator.h"
#include "tests/check.h"

#include <cstdint>

namespace {
bool alignedTo(const void *p, size_t align) { return reinterpret_cast<uintptr_t>(p) % align == 0; }
} // namespace

TEST(bump_allocations_are_aligned_and_in_order)
{
    StaticBumpAllocator<256> memory("test");
    char *a = static_cast<char *>(memory.alloc(1, 1));
    char *b = static_cast<char *>(memory.alloc(4, 4)); // must skip 3 padding bytes
    char *c = static_cast<char *>(memory.alloc(8, 8));
    CHECK(alignedTo(b, 4) && alignedTo(c, 8));
    CHECK(a < b && b < c);
    CHECK(b - a == 4);            // 1 byte + 3 padding
    CHECK(memory.used() == 16);   // 1 + 3 pad + 4 + 8
}

TEST(bump_allocator_panics_when_full_and_stays_usable)
{
    StaticBumpAllocator<64> memory("small");
    memory.alloc(48, 1);
    CHECK_PANICS(memory.alloc(32, 1));
    CHECK(memory.used() == 48);   // the failed request didn't consume anything
    memory.alloc(16, 1);          // exactly fills it
    CHECK(memory.used() == 64);
}

TEST(bump_allocator_reset_starts_over)
{
    StaticBumpAllocator<64> memory("reset");
    void *first = memory.alloc(10, 1);
    memory.alloc(20, 1);
    memory.reset();
    CHECK(memory.used() == 0);
    CHECK(memory.alloc(10, 1) == first);
}

TEST(bump_make_constructs_objects)
{
    struct Pair
    {
        int a, b;
        Pair(int a, int b) : a(a), b(b) {}
    };
    StaticBumpAllocator<64> memory("make");
    Pair *p = memory.make<Pair>(3, 4);
    CHECK(p->a == 3 && p->b == 4);
    CHECK(alignedTo(p, alignof(Pair)));
}

TEST(bump_alloc_array)
{
    StaticBumpAllocator<64> memory("array");
    int *xs = memory.allocArray<int>(5);
    for (int i = 0; i < 5; i++)
        xs[i] = i * i;
    CHECK(xs[4] == 16);
    CHECK(memory.used() == 5 * sizeof(int));
}

TEST(bad_alignment_panics)
{
    StaticBumpAllocator<64> memory("align");
    CHECK_PANICS(memory.alloc(4, 3));
}

TEST(bump_allocators_share_a_block_from_both_ends)
{
    alignas(std::max_align_t) static uint8_t block[256];
    BumpAllocator low("low", block, 256), high("high", block, 256);
    BumpAllocator::shareBlock(low, high);
    uint8_t *a = static_cast<uint8_t *>(low.alloc(100, 4));
    uint8_t *b = static_cast<uint8_t *>(high.alloc(100, 4));
    CHECK(a == block && b == block + 156); // from the start, and down from the end
    CHECK(low.available() == 56 && high.available() == 56);
    CHECK_PANICS(low.alloc(57, 1)); // into the other's memory

    high.reset(); // only its end: the other's objects stay
    CHECK(low.used() == 100 && low.available() == 156);
    uint8_t *c = static_cast<uint8_t *>(high.alloc(10, 8)); // 246 rounded down to a multiple of 8
    CHECK(c == block + 240 && high.used() == 16);
}
