// Tests for core/memory/span_allocator.h.

#include "duality/core/memory/span_allocator.h"
#include "tests/check.h"

TEST(span_allocator_takes_the_lowest_aligned_gap)
{
    SpanAllocator<8> memory(1024);
    CHECK(memory.allocate(10) == 0);
    CHECK(memory.allocate(16, 16) == 16); // 10 rounded up to the next multiple of 16
    CHECK(memory.allocate(4) == 10);      // the gap left by the alignment
    CHECK(memory.takenBytes() == 30);
    CHECK(memory.spanCount() == 3);
    CHECK(memory.span(0).start == 0 && memory.span(1).start == 10 && memory.span(2).start == 16);
}

TEST(span_allocator_reuses_freed_gaps_first_fit)
{
    SpanAllocator<8> memory(100);
    const int a = memory.allocate(30), b = memory.allocate(30), c = memory.allocate(30);
    CHECK(a == 0 && b == 30 && c == 60);
    CHECK(memory.allocate(20) == -1); // only 10 left at the end
    CHECK(memory.free(b));
    CHECK(!memory.free(b)); // already free
    CHECK(memory.allocate(20) == 30);
    CHECK(memory.allocate(10) == 50);
    CHECK(memory.allocate(10) == 90);
    CHECK(memory.largestFree() == 0);
}

TEST(span_allocator_fragmentation_blocks_a_large_request)
{
    SpanAllocator<16> memory(64);
    int at[8];
    for (int i = 0; i < 8; i++)
        at[i] = memory.allocate(8);
    for (int i = 0; i < 8; i += 2)
        memory.free(at[i]); // 32 bytes free, in four 8-byte holes
    CHECK(memory.takenBytes() == 32);
    CHECK(memory.largestFree() == 8);
    CHECK(memory.allocate(16) == -1);
    memory.free(at[1]); // joins the holes at 0 and 16: 24 bytes
    CHECK(memory.largestFree() == 24);
    CHECK(memory.allocate(16) == 0);
}

TEST(span_allocator_searches_within_a_window)
{
    SpanAllocator<8> memory(1000);
    CHECK(memory.allocate(100, 1, 500, 1000) == 500);
    CHECK(memory.allocate(450, 1, 500, 1000) == -1); // 400 left in the window
    CHECK(memory.allocate(400, 1, 500, 1000) == 600);
    CHECK(memory.allocate(100, 1, 450, 700) == -1);  // 450..500 is too small, the rest taken
    CHECK(memory.allocate(50, 1, 450, 700) == 450);
}

TEST(span_allocator_exact_ranges_and_overlaps)
{
    SpanAllocator<8> memory(256);
    CHECK(memory.allocateAt(64, 64));
    CHECK(!memory.allocateAt(100, 8)); // inside the first
    CHECK(!memory.allocateAt(250, 8)); // past the end
    CHECK(memory.isFree(0, 64) && !memory.isFree(60, 8));
    CHECK(memory.overlapEnd(60, 8) == 128);
    CHECK(memory.overlapEnd(0, 32) == 0);
    CHECK(memory.overlapEnd(250, 8) == 257); // leaves the region
    CHECK(memory.allocate(64) == 0);
    CHECK(memory.allocate(65) == 128);
}

TEST(span_allocator_fails_cleanly_when_its_table_is_full)
{
    SpanAllocator<2> memory(100);
    CHECK(memory.allocate(10) == 0);
    CHECK(memory.allocate(10) == 10);
    CHECK(memory.allocate(10) == -1);
    CHECK(!memory.allocateAt(50, 10));
    memory.free(0);
    CHECK(memory.allocate(10) == 0);
}
