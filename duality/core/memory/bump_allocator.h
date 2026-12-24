// Bump allocator: hands out memory from one fixed block by "bumping" an offset.
//
//   block:  [ obj A | obj B |pad| obj C |........ free ........]
//           ^ memory_                    ^ memory_ + used_
//
// Why: C++ has no garbage collector, and using the heap object by object on a
// 4 MB machine risks leaks, use-after-free and fragmentation. But most objects
// share a lifetime with others (all nodes of a scene live exactly as long as
// the scene), so we take one block per lifetime group, hand out consecutive
// pieces of it, and discard the whole block at once when the group ends.
//
//   alloc()  constant time, a few instructions; no per-object bookkeeping
//   reset()  frees everything at once; the block refills from the start (no gaps)
//   budget   used() / capacity() is an exact, displayable number
//
// Individual objects can't be freed (use a pool for that). reset() does NOT
// run destructors: whoever owns the objects destroys them first (the scene
// tree will do this for nodes).

#pragma once

#include <cstddef>
#include <cstdint>
#include <new>     // placement new
#include <utility> // std::forward

class BumpAllocator
{
public:
    BumpAllocator(const char *name, void *memory, size_t capacity)
        : name_(name), memory_(static_cast<uint8_t *>(memory)), capacity_(capacity) {}

    // Not copyable: two allocators handing out the same memory would be a bug.
    BumpAllocator(const BumpAllocator &) = delete;
    BumpAllocator &operator=(const BumpAllocator &) = delete;

    // Raw memory, rounded up to `align`. Panics with a clear message when full.
    void *alloc(size_t size, size_t align = alignof(std::max_align_t));

    // Construct a T inside the block: memory.make<Bow>(args...).
    // `Args&&... args` + std::forward passes the arguments through to T's
    // constructor exactly as given (a "perfect forwarding" variadic template).
    template <class T, class... Args>
    T *make(Args &&...args)
    {
        void *memory = alloc(sizeof(T), alignof(T));
        return new (memory) T(std::forward<Args>(args)...); // placement new: construct at `memory`
    }

    // Memory for `count` T's in a row (an array). Not constructed: only for
    // simple types such as pointers and numbers that need no constructor.
    template <class T>
    T *allocArray(size_t count)
    {
        return static_cast<T *>(alloc(sizeof(T) * count, alignof(T)));
    }

    void reset() { used_ = 0; }
    // Gives back everything handed out since used() was `mark`: a pass's own scratch.
    void rewind(size_t mark) { used_ = mark; }

    const char *name() const { return name_; }
    size_t used() const { return used_; }
    size_t capacity() const { return capacity_; }
    // What this one can still take: its block, less what it and its partner (shareBlock) use.
    size_t available() const { return capacity_ - used_ - (partner_ ? partner_->used_ : 0); }

    // Two allocators over the same block, one from each end (a double-ended stack):
    //
    //     [ low's objects ->   ......... free .........   <- high's objects ]
    //
    // `low` fills it from the start, `high` from the end, so either can use whatever the
    // other doesn't, and each resets on its own (the two screens' scenes, scene_stage.h).
    // Both must have been constructed over the same block, and be empty.
    static void shareBlock(BumpAllocator &low, BumpAllocator &high);

private:
    const char *name_;
    uint8_t *memory_;
    size_t capacity_;
    size_t used_ = 0;                        // from its end of the block
    const BumpAllocator *partner_ = nullptr; // shareBlock: the one at the other end
    bool fromEnd_ = false;                   // shareBlock's `high`: hands out memory downwards
};

// A bump allocator that owns its block as an N-byte array. Declared as a
// global/static, the block is static memory: reserved when the program is
// built, never taken from the heap.
template <size_t N>
class StaticBumpAllocator : public BumpAllocator
{
    alignas(std::max_align_t) uint8_t storage_[N];

public:
    explicit StaticBumpAllocator(const char *name) : BumpAllocator(name, storage_, N) {}
};
