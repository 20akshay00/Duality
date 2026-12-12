// G11: video memory the shown frame uses is never reused or rewritten before present()
// (platform/frame_safe_allocator.h, platform/vram_write_queue.h).

#include "duality/platform/frame_safe_allocator.h"
#include "duality/platform/vram_write_queue.h"
#include "tests/check.h"

#include <cstring>

TEST(a_shown_run_freed_is_not_reused_before_present)
{
    FrameSafeAllocator<16> books;
    const int shown = books.allocate(4);
    books.presented(); // now on screen
    CHECK(books.free(shown));
    CHECK(books.isWaiting(shown));
    const int next = books.allocate(4);
    CHECK(next == 4); // not 0: the shown frame still points there
    books.presented();
    CHECK(!books.isWaiting(shown));
    CHECK(books.allocate(4) == 0); // free again
}

TEST(a_run_allocated_and_freed_in_one_frame_is_free_at_once)
{
    FrameSafeAllocator<16> books;
    const int run = books.allocate(4);
    CHECK(books.isFresh(run) && books.isFresh(run + 3) && !books.isFresh(run + 4));
    CHECK(books.free(run));
    CHECK(books.waitingCount() == 0);
    CHECK(books.allocate(4) == run);
}

TEST(fresh_ends_at_present)
{
    FrameSafeAllocator<16> books;
    const int run = books.allocate(2);
    books.presented();
    CHECK(!books.isFresh(run));
}

TEST(a_full_allocator_releases_the_waiting_frees_and_says_so)
{
    FrameSafeAllocator<8> books;
    const int a = books.allocate(8);
    books.presented();
    books.free(a);
    bool released = false;
    CHECK(books.allocate(8, &released) == 0);
    CHECK(released);
    CHECK(books.waitingCount() == 0);
    released = false;
    CHECK(books.allocate(1, &released) == -1); // full, nothing waiting: plain failure
    CHECK(!released);
}

TEST(freeing_twice_or_an_unknown_run_fails)
{
    FrameSafeAllocator<16> books;
    const int run = books.allocate(2);
    books.presented();
    CHECK(books.free(run));
    CHECK(!books.free(run));
    CHECK(!books.free(5));
}

TEST(a_later_write_to_the_same_place_replaces_the_earlier)
{
    VramWriteQueue queue;
    uint8_t vram[8] = {};
    const uint8_t first[4] = {1, 1, 1, 1}, second[4] = {2, 2, 2, 2};
    CHECK(queue.add(vram, first, 4));
    CHECK(queue.add(vram, second, 4));
    CHECK(queue.count() == 1);
    queue.copyWithin(1000, [](uint8_t *to, const uint8_t *from, uint32_t n) { std::memcpy(to, from, n); });
    CHECK(vram[0] == 2 && vram[3] == 2 && vram[4] == 0);
    CHECK(queue.count() == 0);
}

TEST(writes_past_the_budget_wait_for_the_next_vblank)
{
    VramWriteQueue queue;
    uint8_t vram[64] = {}, source[16];
    std::memset(source, 7, sizeof source);
    queue.add(vram, source, 16);
    queue.add(vram + 16, source, 16);
    queue.add(vram + 32, source, 16);
    auto copy = [](uint8_t *to, const uint8_t *from, uint32_t n) { std::memcpy(to, from, n); };
    CHECK(queue.copyWithin(40, copy) == 32);
    CHECK(queue.count() == 1 && queue[0].to == vram + 32 && vram[32] == 0);
    CHECK(queue.copyWithin(8, copy) == 16); // the first always goes
    CHECK(vram[47] == 7 && queue.count() == 0);
}

TEST(writes_into_a_freed_run_are_dropped)
{
    VramWriteQueue queue;
    uint8_t vram[64] = {}, source[8] = {};
    queue.add(vram, source, 8);
    queue.add(vram + 16, source, 8);
    queue.add(vram + 32, source, 8);
    queue.dropInside(vram + 16, vram + 32);
    CHECK(queue.count() == 2 && queue[0].to == vram && queue[1].to == vram + 32);
}

TEST(a_full_queue_refuses)
{
    VramWriteQueue queue;
    static uint8_t vram[VramWriteQueue::CAPACITY + 1];
    const uint8_t source[1] = {};
    for (int i = 0; i < VramWriteQueue::CAPACITY; i++)
        CHECK(queue.add(vram + i, source, 1));
    CHECK(!queue.add(vram + VramWriteQueue::CAPACITY, source, 1));
}
