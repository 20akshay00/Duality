// Coroutines (docs/game-features-plan.md, F13): each kind of wait, awaiting another coroutine,
// stopping (the owner leaves, cancel(), from inside), a signal destroyed while awaited, and the
// pool's limits.

#include "duality/nodes/object/coroutine.h"
#include "duality/nodes/tree/scene_tree.h"
#include "tests/check.h"

#include <string>
#include <tuple>

namespace {

std::string trace; // what the coroutines did, in order

// Ends `n` frames. A coroutine started by the test counts as started during the first one's
// process(), so waitFrames(k) resumes in the (k + 1)th update: k frames later.
void frames(int n)
{
    for (int i = 0; i < n; i++)
        coroutines::update();
}

struct Emitter : Node
{
    Signal<int> number;
    Signal<> ping;
    Signal<Emitter &, int> pair;
};

// Appends its name to `trace` when destroyed: shows a frame's locals were destroyed.
struct Marker
{
    const char *name;
    ~Marker() { trace += name; }
};

struct Actor : Node
{
    Emitter *emitter = nullptr;
    int got = 0;
    bool ready = false;

    Coroutine waitNumber()
    {
        trace += "a";
        got = co_await emitter->number;
        trace += "b";
    }
    Coroutine waitPingThenPair()
    {
        co_await emitter->ping;
        auto [who, n] = co_await emitter->pair;
        got = n + (&who == emitter ? 100 : 0);
    }
    Coroutine waitThree()
    {
        co_await waitFrames(3);
        trace += "f";
    }
    Coroutine waitHalfSecondAndZero()
    {
        co_await waitFrames(0); // doesn't wait
        trace += "0";
        co_await waitSeconds(fx12(0.5));
        trace += "s";
    }
    Coroutine waitReady()
    {
        co_await waitUntil([this] { return ready; });
        trace += "u";
    }
    Coroutine inner()
    {
        trace += "c";
        co_await waitFrames(2);
        trace += "C";
    }
    Coroutine outer()
    {
        trace += "p";
        co_await inner();
        trace += "P";
        co_await quick(); // ends at once: no wait
        trace += "Q";
    }
    Coroutine quick()
    {
        trace += "q";
        co_return;
    }
    Coroutine holdMarker()
    {
        Marker m{"~"};
        co_await emitter->number;
        trace += "never";
    }
    Coroutine leaves()
    {
        trace += "1";
        parent()->removeChild(*this); // stops it, but at the next co_await: it is running
        trace += "2";
        co_await waitFrames(1);
        trace += "never";
    }
    Coroutine big()
    {
        volatile char buffer[DL_COROUTINE_FRAME_BYTES]; // lives across the wait: in the frame
        buffer[0] = 1;
        co_await waitFrames(1);
        buffer[1] = buffer[0];
    }
};

struct Scene
{
    Node root;
    Emitter emitter;
    Actor actor;
    SceneTree tree;
    Scene()
    {
        trace.clear();
        root.addChild(emitter);
        root.addChild(actor);
        actor.emitter = &emitter;
        tree.setRoot(root);
    }
    ~Scene() { coroutines::cancelAll(); }
};

} // namespace

TEST(coroutine_signal_wait_gives_back_the_value_once)
{
    Scene s;
    const int connections = signals::connectionsUsed();
    Coroutine c = s.actor.waitNumber();
    CHECK(trace == "a"); // ran at once, up to the wait
    CHECK(c.isRunning());
    CHECK(signals::connectionsUsed() == connections + 1);
    s.emitter.number.emit(7);
    CHECK(trace == "ab"); // resumed inside the emit
    CHECK(s.actor.got == 7);
    CHECK(!c.isRunning());
    CHECK(coroutines::running() == 0);
    CHECK(signals::connectionsUsed() == connections); // the one-shot connection ended
    s.emitter.number.emit(8);
    CHECK(s.actor.got == 7);
}

TEST(coroutine_signal_wait_without_and_with_several_values)
{
    Scene s;
    s.actor.waitPingThenPair();
    s.emitter.pair.emit(s.emitter, 1); // not waiting on it yet
    CHECK(s.actor.got == 0);
    s.emitter.ping.emit();
    s.emitter.pair.emit(s.emitter, 5);
    CHECK(s.actor.got == 105);
}

TEST(coroutine_waits_whole_frames)
{
    Scene s;
    s.actor.waitThree();
    frames(3);
    CHECK(trace.empty());
    frames(1);
    CHECK(trace == "f");

    trace.clear();
    s.actor.waitHalfSecondAndZero();
    CHECK(trace == "0");
    frames(30);
    CHECK(trace == "0");
    frames(1);
    CHECK(trace == "0s");
}

TEST(coroutine_waits_until_a_condition)
{
    Scene s;
    s.actor.waitReady();
    frames(5);
    CHECK(trace.empty());
    s.actor.ready = true;
    frames(1);
    CHECK(trace == "u");

    trace.clear();
    s.actor.waitReady(); // true already: no wait
    CHECK(trace == "u");
    CHECK(coroutines::running() == 0);
}

TEST(coroutine_awaits_another_to_its_end)
{
    Scene s;
    s.actor.outer();
    CHECK(trace == "pc");
    frames(3);
    CHECK(trace == "pcCPqQ");
    CHECK(coroutines::running() == 0);
}

TEST(coroutine_stops_when_its_node_leaves_the_tree)
{
    Scene s;
    const int connections = signals::connectionsUsed();
    Coroutine c = s.actor.holdMarker();
    CHECK(c.isRunning());
    s.root.removeChild(s.actor);
    CHECK(!c.isRunning());
    CHECK(trace == "~"); // its locals were destroyed
    CHECK(signals::connectionsUsed() == connections);
    s.emitter.number.emit(1);
    CHECK(trace == "~");
}

TEST(coroutine_cancel_and_leaving_from_inside)
{
    Scene s;
    Coroutine c = s.actor.holdMarker();
    c.cancel();
    CHECK(!c.isRunning());
    CHECK(trace == "~");
    c.cancel(); // again, and on a slot that may be reused: nothing

    trace.clear();
    Coroutine self = s.actor.leaves();
    CHECK(trace == "12");
    CHECK(!self.isRunning());
    frames(2);
    CHECK(trace == "12");
}

TEST(coroutine_outlives_the_signal_it_awaits)
{
    Scene s;
    Coroutine c;
    {
        Emitter gone;
        s.actor.emitter = &gone;
        c = s.actor.holdMarker();
    } // the signal ends the waiter connection
    CHECK(c.isRunning()); // waits for good, until its node leaves
    s.root.removeChild(s.actor);
    CHECK(!c.isRunning());
    CHECK(trace == "~");
}

TEST(coroutine_pool_limits_panic)
{
    Scene s;
    CHECK_PANICS(s.actor.big()); // its frame is bigger than DL_COROUTINE_FRAME_BYTES
    CHECK(coroutines::largestFrameBytes() > DL_COROUTINE_FRAME_BYTES);
    for (int i = 0; i < DL_COROUTINES; i++)
        s.actor.waitThree();
    CHECK(coroutines::running() == DL_COROUTINES);
    CHECK_PANICS(s.actor.waitThree());
    frames(4);
    CHECK(coroutines::running() == 0);
}
