#include "duality/nodes/object/coroutine.h"
#include "duality/nodes/tree/idle_frames.h"
#include "duality/nodes/tree/pausing.h"

#include "duality/core/assert.h"

// The pool: frame bytes in one array (a frame's address gives its slot), records in another.
// Zero-initialised statics, as the signal pool: nothing runs at start-up.

namespace {

enum class Wait : uint8_t
{
    None,   // running, or waiting on a signal or a coroutine (someone else resumes it)
    Frames, // until frameCounter reaches due
    Until   // until check(context)
};

struct alignas(8) FrameBytes
{
    unsigned char bytes[DL_COROUTINE_FRAME_BYTES];
};
static_assert(DL_COROUTINE_FRAME_BYTES % 8 == 0, "DL_COROUTINE_FRAME_BYTES must be a multiple of 8");

struct Record
{
    std::coroutine_handle<> handle;
    Node *owner;
    bool (*check)(void *);
    void *context;
    uint32_t due;
    uint16_t generation;          // counts reuses, so an old Coroutine handle doesn't name a new one
    int16_t continuation;         // the slot awaiting this one, or -1
    uint16_t continuationGeneration;
    Wait wait;
    bool used, running, cancelled;
};

FrameBytes frames[DL_COROUTINES];
Record records[DL_COROUTINES];
int used = 0;
int largest = 0;
uint32_t frameCounter = 0; // coroutines::update() calls so far

void destroy(Record &r)
{
    r.wait = Wait::None;
    r.handle.destroy(); // the locals' destructors run (a signal wait disconnects); freeFrame
}

} // namespace

// Node's flag says whether a scan is needed when it leaves (node.h).
struct CoroutinePool
{
    static void own(Node &n) { n.ownsCoroutines_ = true; }
    static void cancelOwnedBy(Node &n)
    {
        n.ownsCoroutines_ = false;
        for (int i = 0; i < DL_COROUTINES; i++)
            if (records[i].used && records[i].owner == &n)
                coroutines::detail::cancel(i, records[i].generation);
    }
};

void Node::coroutinesOnExit() { CoroutinePool::cancelOwnedBy(*this); }

namespace coroutines::detail {

void *allocateFrame(std::size_t bytes)
{
    if (int(bytes) > largest)
        largest = int(bytes);
    DL_ASSERT(bytes <= DL_COROUTINE_FRAME_BYTES,
              "a coroutine needs %d bytes, more than %d (Project Settings > Engine limits > Coroutine size)",
              int(bytes), DL_COROUTINE_FRAME_BYTES);
    for (int i = 0; i < DL_COROUTINES; i++)
        if (!records[i].used)
        {
            Record &r = records[i];
            const uint16_t generation = r.generation;
            r = Record{};
            r.generation = generation;
            r.used = true;
            r.continuation = -1;
            used++;
            return frames[i].bytes;
        }
    DL_PANIC("more than %d coroutines running (Project Settings > Engine limits > Coroutines)", DL_COROUTINES);
}

void freeFrame(void *frame)
{
    Record &r = records[slotOf(frame)];
    r.used = false;
    r.generation++;
    used--;
}

int slotOf(const void *insideFrame)
{
    const auto offset = reinterpret_cast<uintptr_t>(insideFrame) - reinterpret_cast<uintptr_t>(frames);
    return int(offset / sizeof(FrameBytes));
}

void started(int slot, Node *owner, std::coroutine_handle<> handle)
{
    Record &r = records[slot];
    r.owner = owner;
    r.handle = handle;
    r.running = true;
    CoroutinePool::own(*owner);
}

uint16_t generationOf(int slot) { return records[slot].generation; }

bool suspend(int slot)
{
    Record &r = records[slot];
    if (r.cancelled)
    {
        destroy(r); // stopped while it ran: now it is paused, so its frame can go
        return false;
    }
    r.running = false;
    return true;
}

void resume(int slot)
{
    Record &r = records[slot];
    r.wait = Wait::None;
    r.running = true;
    r.handle.resume(); // the record may be free (or reused) when this returns
}

void finish(int slot)
{
    Record &r = records[slot];
    const int next = r.continuation;
    const uint16_t nextGeneration = r.continuationGeneration;
    destroy(r);
    if (next >= 0 && records[next].used && records[next].generation == nextGeneration)
        resume(next);
}

void waitFrames(int slot, int count)
{
    Record &r = records[slot];
    r.wait = Wait::Frames;
    r.due = frameCounter + uint32_t(count); // the pass that sees frameCounter == due: count frames on
}

void waitUntil(int slot, bool (*check)(void *), void *context)
{
    Record &r = records[slot];
    r.wait = Wait::Until;
    r.check = check;
    r.context = context;
}

bool isRunning(int slot, uint16_t generation) { return records[slot].used && records[slot].generation == generation; }

void awaitCoroutine(int awaited, uint16_t generation, int waiting)
{
    Record &r = records[awaited];
    if (!r.used || r.generation != generation)
    {
        resume(waiting); // it ended between await_ready and here: can't happen today, but cheap to be safe
        return;
    }
    DL_ASSERT(r.continuation < 0, "two coroutines await the same coroutine");
    r.continuation = int16_t(waiting);
    r.continuationGeneration = records[waiting].generation;
}

void cancel(int slot, uint16_t generation)
{
    Record &r = records[slot];
    if (!r.used || r.generation != generation)
        return;
    if (r.running)
        r.cancelled = true; // its next co_await or its end destroys it
    else
        destroy(r);
}

int framesFor(fx12 seconds)
{
    constexpr fx12 LONGEST = 3600; // seconds * 60 stays inside fx12's range, as Timer
    if (seconds > LONGEST)
        seconds = LONGEST;
    return (seconds * 60).roundToInt();
}

} // namespace coroutines::detail

namespace coroutines {

void update()
{
    // A resumed coroutine may start or end others, in any slot: each slot is checked once, and one
    // that starts waiting during this pass is first checked next frame (its due is later, or it
    // was not a waiting slot when the loop passed it).
    frameCounter += uint32_t(idle_frames::step() - 1); // the idle frames before this one
    for (int i = 0; i < DL_COROUTINES; i++)
    {
        Record &r = records[i];
        if (!r.used || r.running)
            continue;
        if (r.wait != Wait::None && !pausing::runs(*r.owner))
        {
            r.due += uint32_t(idle_frames::step()); // held: as far from its due frame as before
            continue;
        }
        const pausing::InputOf input(r.owner); // a condition, or the code after the wait, may read it
        if ((r.wait == Wait::Frames && int32_t(frameCounter - r.due) >= 0) ||
            (r.wait == Wait::Until && r.check(r.context)))
            detail::resume(i);
    }
    frameCounter++; // after the pass: a wait of n made during this frame resumes n frames later
    // Wake for the waits: a frame wait on its due frame (the pass there sees frameCounter + step - 1),
    // a condition every frame. A wait for a signal wakes with whatever emits it.
    for (int i = 0; i < DL_COROUTINES; i++)
    {
        const Record &r = records[i];
        if (!r.used || r.running || r.wait == Wait::None || !pausing::runs(*r.owner))
            continue; // (a held one: pausing::beginFrame asks for the frame it goes on in)
        if (r.wait == Wait::Frames)
            idle_frames::requestFrameIn(int(int32_t(r.due - frameCounter)) + 1);
        else if (r.wait == Wait::Until)
            idle_frames::requestFrame();
    }
}

int running() { return used; }
int largestFrameBytes() { return largest; }

void cancelAll()
{
    for (int i = 0; i < DL_COROUTINES; i++)
        if (records[i].used)
            detail::cancel(i, records[i].generation);
}

} // namespace coroutines
