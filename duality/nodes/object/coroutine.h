// Coroutines: a node's function that waits (Godot's `await`). Plan: docs/game-features-plan.md, F13.
//
// A C++20 coroutine is a function the compiler can pause at a `co_await` and resume later from
// the same line. Its local variables and the point it reached live in a "coroutine frame" kept
// apart from the stack, because the function returns to its caller while paused. Here:
//
//   - Frames come from a fixed pool (DL_COROUTINES frames of DL_COROUTINE_FRAME_BYTES): the
//     promise's operator new below hands one out, so no coroutine touches the heap. The compiler
//     decides a frame's size (locals + one awaiter per co_await + bookkeeping); too big panics,
//     naming the size needed.
//   - A coroutine runs at once when called, up to its first co_await that has to wait.
//   - Its owner is the node it is a member of (or a free function's first argument, a node).
//     When the owner leaves the tree, its coroutines are destroyed where they wait, their locals'
//     destructors run, and they never resume: as a node's tweens stop.
//   - Destroying a coroutine while it runs (its own code removes its node) is deferred to its
//     next co_await or its end: a frame is never freed under the code using it.
//   - A signal wait is a one-shot waiter connection (signal.h) held by the awaiter in the frame;
//     it ends when it fires, when the frame is destroyed, or when the signal is.
//   - Frame waits (waitFrames, waitSeconds, waitUntil) are checked by coroutines::update(), once
//     a frame after the tweens (app.cpp).

#pragma once

#include "duality/core/math/scalar/fixed.h"
#include "duality/core/memory/engine_limits.h" // DL_COROUTINES, DL_COROUTINE_FRAME_BYTES
#include "duality/nodes/object/node.h"
#include "duality/nodes/object/signal.h"

#include <coroutine>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <tuple>
#include <type_traits>

/// @page Coroutines
/// A function that waits: for a signal, for frames, for a condition or for another coroutine,
/// then carries on from the same line. A turn, a cutscene or a menu flow reads top to bottom:
///
///     Coroutine Battle::playTurn()
///     {
///         hero->playAttack();
///         co_await hero->animationFinished;          // waits for the signal
///         Tween &flash = createTween();
///         flash.tweenProperty(*enemy, "modulate", Color{31, 31, 31}, 4);
///         co_await flash.finished;                   // a tween is a signal too
///         int choice = co_await menu->chosen;        // a signal's value comes back
///         co_await waitSeconds(0.5_fx);
///         co_await waitUntil([this] { return input::pressed("confirm"); });
///         co_await enemyTurn();                      // another coroutine, to its end
///     }
///
/// A coroutine is a member function of a node returning `Coroutine` (or a free function whose
/// first argument is a node). Calling it starts it at once; it runs until it has to wait. It
/// stops for good when its node leaves the tree. Take arguments by value: a reference may name
/// something gone by the time the coroutine resumes.
///
/// A signal wait ends when the signal is emitted. If the signal's node is destroyed first, the
/// coroutine never resumes (it ends with its own node). A coroutine awaiting another that is
/// stopped (its node left) never resumes either.
///
/// Limits: 8 coroutines at once, each with at most 256 bytes of local variables and waits
/// (Project Settings > Engine limits); more panics, naming the size a coroutine needs. A
/// battle turn that awaits five things takes about 70 bytes on the DS; the PC's are larger
/// (8-byte pointers). The resource monitor (F4 in the PC host) shows the largest one so far.

class Coroutine;

namespace coroutines::detail {

// Calls into coroutine.cpp: the pool, the waits, resuming. `slot` is the frame's index.
void *allocateFrame(std::size_t bytes);
void freeFrame(void *frame);
int slotOf(const void *insideFrame);
void started(int slot, Node *owner, std::coroutine_handle<> handle);
uint16_t generationOf(int slot);
// At a co_await that waits: false if the coroutine was stopped while it ran (it is destroyed
// now: the awaiter must not touch anything after).
bool suspend(int slot);
void resume(int slot);
void finish(int slot); // at its end: destroys the frame, resumes whoever awaited it
void waitFrames(int slot, int frames);
void waitUntil(int slot, bool (*check)(void *), void *context);
bool isRunning(int slot, uint16_t generation);
void awaitCoroutine(int awaited, uint16_t generation, int waiting);
void cancel(int slot, uint16_t generation);

template <class T>
Node *ownerFrom(T &first)
{
    using Plain = std::remove_cv_t<T>;
    static_assert(std::is_base_of_v<Node, Plain>,
                  "a Coroutine is a member function of a node, or a free function whose first argument is a node");
    return const_cast<Plain *>(&first);
}

} // namespace coroutines::detail

/// A running coroutine, as returned by calling one. Keeping it is optional: it can be awaited
/// (`co_await other;`), asked isRunning() or stopped with cancel().
class Coroutine
{
public:
    // The compiler's hooks (the "promise"): where the frame comes from, what the caller gets
    // back, what happens at the start and at the end.
    struct promise_type
    {
        template <class First, class... Rest>
        explicit promise_type(First &first, Rest &...) : slot(coroutines::detail::slotOf(this))
        {
            coroutines::detail::started(slot, coroutines::detail::ownerFrom(first),
                                        std::coroutine_handle<promise_type>::from_promise(*this));
        }
        promise_type() = delete; // a free function with no node first: nothing would own it

        static void *operator new(std::size_t bytes) { return coroutines::detail::allocateFrame(bytes); }
        static void operator delete(void *frame) { coroutines::detail::freeFrame(frame); }

        Coroutine get_return_object() { return Coroutine(slot, coroutines::detail::generationOf(slot)); }
        std::suspend_never initial_suspend() noexcept { return {}; } // runs at once
        struct FinalAwaiter
        {
            bool await_ready() noexcept { return false; }
            void await_suspend(std::coroutine_handle<promise_type> h) noexcept
            {
                coroutines::detail::finish(h.promise().slot); // destroys the frame: nothing after
            }
            void await_resume() noexcept {}
        };
        FinalAwaiter final_suspend() noexcept { return {}; }
        void return_void() {}
        void unhandled_exception() {}

        int slot;
    };
    using Handle = std::coroutine_handle<promise_type>;

    Coroutine() = default;

    /// True until the coroutine reaches its end or is stopped.
    bool isRunning() const { return slot_ >= 0 && coroutines::detail::isRunning(slot_, generation_); }
    /// Stops the coroutine where it waits; it never resumes. Its own code may call this: it then
    /// stops at its next co_await.
    void cancel()
    {
        if (slot_ >= 0)
            coroutines::detail::cancel(slot_, generation_);
    }

    // co_await on a coroutine: waits until it ends (at once if it has).
    struct Awaiter
    {
        int slot;
        uint16_t generation;
        bool await_ready() const { return slot < 0 || !coroutines::detail::isRunning(slot, generation); }
        void await_suspend(Handle h)
        {
            const int waiting = h.promise().slot;
            if (coroutines::detail::suspend(waiting))
                coroutines::detail::awaitCoroutine(slot, generation, waiting);
        }
        void await_resume() {}
    };
    Awaiter operator co_await() const { return {slot_, generation_}; }

private:
    Coroutine(int slot, uint16_t generation) : slot_(int16_t(slot)), generation_(generation) {}
    int16_t slot_ = -1;
    uint16_t generation_ = 0;
};

namespace coroutines::detail {

// The non-template front of a signal awaiter: a waiter connection's link points at `connection`,
// the first member of a standard-layout struct, so the link converts back to the awaiter.
struct SignalWaitLink
{
    Connection *connection = nullptr; // nullptr: not connected (fired, or the signal is gone)
    int slot = -1;
};
static_assert(std::is_standard_layout_v<SignalWaitLink>);

// What `co_await signal` gives back: nothing, the one value (a reference stays one), or a tuple.
template <class... Args>
struct SignalResult
{
    using Type = std::tuple<Args...>;
};
template <>
struct SignalResult<>
{
    using Type = void;
};
template <class Arg>
struct SignalResult<Arg>
{
    using Type = Arg;
};

template <class... Args>
struct SignalAwaiter : SignalWaitLink
{
    Signal<Args...> *signal;
    std::optional<std::tuple<Args...>> values; // what the emit passed, for await_resume

    explicit SignalAwaiter(Signal<Args...> &s) : signal(&s) {}
    SignalAwaiter(const SignalAwaiter &) = delete; // the connection points into this object
    ~SignalAwaiter()
    {
        if (connection)
            SignalBase::disconnectWaiter(connection); // the frame is destroyed while waiting
    }

    bool await_ready() const { return false; }
    void await_suspend(Coroutine::Handle h)
    {
        slot = h.promise().slot;
        if (suspend(slot))
            signal->connectWaiter(&connection, &fire);
    }
    typename SignalResult<Args...>::Type await_resume()
    {
        if constexpr (sizeof...(Args) == 1)
            return std::get<0>(*values);
        else if constexpr (sizeof...(Args) > 1)
            return *values;
    }

    static void fire(Connection &c, Args... args)
    {
        auto *self = static_cast<SignalAwaiter *>(reinterpret_cast<SignalWaitLink *>(c.waiterLink));
        SignalBase::disconnectWaiter(&c); // one-shot; clears self->connection
        self->values.emplace(args...);
        resume(self->slot); // runs the coroutine to its next wait, inside this emit
    }
};

struct FramesAwaiter
{
    int frames;
    bool await_ready() const { return frames <= 0; }
    void await_suspend(Coroutine::Handle h)
    {
        const int slot = h.promise().slot;
        if (suspend(slot))
            waitFrames(slot, frames);
    }
    void await_resume() {}
};

template <class Check>
struct UntilAwaiter
{
    Check check;
    bool await_ready() { return check(); }
    void await_suspend(Coroutine::Handle h)
    {
        const int slot = h.promise().slot;
        if (suspend(slot))
            waitUntil(slot, &call, this);
    }
    void await_resume() {}
    static bool call(void *self) { return static_cast<UntilAwaiter *>(self)->check(); }
};

int framesFor(fx12 seconds);

} // namespace coroutines::detail

/// `co_await signal;` waits until the signal is emitted and gives back its value: nothing for
/// `Signal<>`, the value for one argument, a std::tuple for more.
template <class... Args>
coroutines::detail::SignalAwaiter<Args...> operator co_await(Signal<Args...> &signal)
{
    return coroutines::detail::SignalAwaiter<Args...>(signal);
}

/// `co_await waitFrames(n);` resumes `n` frames later (60 a second); 0 or less doesn't wait.
inline coroutines::detail::FramesAwaiter waitFrames(int frames) { return {frames}; }

/// `co_await waitSeconds(s);` resumes after `s` seconds, rounded to whole frames like Timer's
/// waitTime; 0 or less doesn't wait. At most 3600 seconds.
inline coroutines::detail::FramesAwaiter waitSeconds(fx12 seconds) { return {coroutines::detail::framesFor(seconds)}; }

/// `co_await waitUntil(condition);` resumes on the first frame `condition()` returns true,
/// checked once a frame after process(); true at once doesn't wait.
template <class Check>
coroutines::detail::UntilAwaiter<Check> waitUntil(Check condition)
{
    return {condition};
}

namespace coroutines {

// Every frame, after tweens::update(): resumes the frame waits that are due.
void update();

int running();          // coroutines in use, of DL_COROUTINES
int largestFrameBytes(); // the largest frame asked for since start-up
void cancelAll();       // (tests)

} // namespace coroutines
