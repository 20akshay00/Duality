// Tests for signals (step 4b): connecting in code, emitting, lifetime (either
// end destroyed), changes during an emit, the record pool, and connections in
// scene files (registry, converter, loader).

#include "duality/asset_pipeline/scenes/scene_converter.h"
#include "duality/asset_pipeline/scenes/scene_writer.h"
#include "duality/nodes/2d/canvas/node2d.h"
#include "duality/nodes/io/scene_data.h"
#include "duality/nodes/object/signal.h"
#include "duality/nodes/tree/scene_tree.h"
#include "tests/check.h"

#include <memory>
#include <string>
#include <vector>

namespace {
std::string calls; // what handlers ran, in order
} // namespace

class Emitter : public Node2D
{
    DL_NODE(Emitter, Node2D)

public:
    Signal<int> fired;
    Signal<Emitter &> touched;
    Signal<> pinged;
};

DL_TYPE(Emitter, DL_SIGNAL(fired), DL_SIGNAL(touched), DL_SIGNAL(pinged));

class Listener : public Node2D
{
    DL_NODE(Listener, Node2D)

public:
    int total = 0;
    Emitter *lastToucher = nullptr;

    void onFired(int v)
    {
        total += v;
        calls += std::string(name()) + ":" + std::to_string(v) + " ";
    }
    void onTouched(Emitter &e) { lastToucher = &e; }
    void onPing() { calls += std::string(name()) + ":ping "; }

    // For changes during an emit: set before emitting.
    Signal<int> *signalToChange = nullptr;
    Listener *other = nullptr;
    void disconnectOther(int)
    {
        calls += std::string(name()) + ":disconnects ";
        signalToChange->disconnect<&Listener::onFired>(other);
    }
    void connectOther(int)
    {
        calls += std::string(name()) + ":connects ";
        if (!signalToChange->isConnected<&Listener::onFired>(other))
            signalToChange->connect<&Listener::onFired>(other);
    }
};

DL_TYPE(Listener, DL_FIELD(total), DL_METHOD(onFired), DL_METHOD(onTouched), DL_METHOD(onPing));

namespace {

int freeTotal = 0;
void onFiredFree(int v) { freeTotal += v; }

struct TestScene
{
    std::vector<uint8_t> bytes;
    SceneData data;
    TestScene(const char *name, std::vector<uint8_t> b) : bytes(std::move(b)), data{name, bytes.data(), 0}
    {
        data.size = uint32_t(bytes.size());
    }
};

} // namespace

// --- In code -------------------------------------------------------------------------------

TEST(signal_calls_handlers_in_connection_order)
{
    calls.clear();
    int before = signals::connectionsUsed();
    Emitter e;
    Listener a, b;
    a.setName("a");
    b.setName("b");
    e.fired.connect<&Listener::onFired>(&b);
    e.fired.connect<&Listener::onFired>(&a);
    e.fired.connect<&onFiredFree>();
    CHECK(e.fired.connectionCount() == 3);
    CHECK(signals::connectionsUsed() == before + 3);

    freeTotal = 0;
    e.fired.emit(5);
    CHECK(calls == "b:5 a:5 ");
    CHECK(a.total == 5 && b.total == 5 && freeTotal == 5);

    e.touched.connect<&Listener::onTouched>(&a);
    e.touched.emit(e);
    CHECK(a.lastToucher == &e);

    e.pinged.emit(); // no connections: nothing happens
}

TEST(signal_connect_disconnect_and_mistakes)
{
    Emitter e;
    Listener a;
    e.fired.connect<&Listener::onFired>(&a);
    CHECK(e.fired.isConnected<&Listener::onFired>(&a));
    CHECK_PANICS(e.fired.connect<&Listener::onFired>(&a)); // twice
    CHECK(e.fired.disconnect<&Listener::onFired>(&a));
    CHECK(!e.fired.disconnect<&Listener::onFired>(&a)); // not connected any more
    CHECK(!e.fired.isConnected<&Listener::onFired>(&a));
    CHECK(e.fired.connectionCount() == 0);
}

// --- Lifetime ------------------------------------------------------------------------------

TEST(destroying_the_target_disconnects_it)
{
    int before = signals::connectionsUsed();
    Emitter e;
    {
        Listener gone;
        e.fired.connect<&Listener::onFired>(&gone);
        e.pinged.connect<&Listener::onPing>(&gone);
        CHECK(signals::connectionsUsed() == before + 2);
    } // ~Node removes both records
    CHECK(e.fired.connectionCount() == 0 && e.pinged.connectionCount() == 0);
    CHECK(signals::connectionsUsed() == before);
    e.fired.emit(1); // must not call the destroyed listener
}

TEST(destroying_the_signal_owner_disconnects_it)
{
    int before = signals::connectionsUsed();
    Listener a;
    {
        Emitter gone;
        gone.fired.connect<&Listener::onFired>(&a);
        gone.touched.connect<&Listener::onTouched>(&a);
    } // ~Signal removes its records, also from a's incoming list
    CHECK(signals::connectionsUsed() == before);
    Emitter e;
    e.fired.connect<&Listener::onFired>(&a); // a's list is intact
    e.fired.emit(2);
    CHECK(a.total == 2);
}

// --- Changes during an emit ----------------------------------------------------------------

TEST(disconnecting_during_an_emit_skips_the_removed_handler)
{
    calls.clear();
    Emitter e;
    Listener a, b;
    a.setName("a");
    b.setName("b");
    a.signalToChange = &e.fired;
    a.other = &b;
    e.fired.connect<&Listener::disconnectOther>(&a);
    e.fired.connect<&Listener::onFired>(&b);
    e.fired.emit(1);
    CHECK(calls == "a:disconnects "); // b was removed before its turn
    CHECK(e.fired.connectionCount() == 1);
}

TEST(connecting_during_an_emit_waits_for_the_next_one)
{
    calls.clear();
    Emitter e;
    Listener a, b;
    a.setName("a");
    b.setName("b");
    a.signalToChange = &e.fired;
    a.other = &b;
    e.fired.connect<&Listener::connectOther>(&a);
    e.fired.emit(1);
    CHECK(calls == "a:connects ");
    calls.clear();
    e.fired.emit(2);
    CHECK(calls == "a:connects b:2 ");
}

TEST(connection_pool_full_panics)
{
    std::vector<std::unique_ptr<Listener>> many;
    Emitter e;
    bool panicked = false;
    for (int i = 0; i <= DL_CONNECTIONS && !panicked; i++)
    {
        many.push_back(std::make_unique<Listener>());
        try
        {
            e.fired.connect<&Listener::onFired>(many.back().get());
        }
        catch (const test::Panic &p)
        {
            panicked = p.message.find("Engine limits > Signal connections") != std::string::npos;
        }
    }
    CHECK(panicked);
    CHECK(signals::connectionsUsed() == DL_CONNECTIONS);
    many.clear(); // destroying the listeners frees every record
    CHECK(e.fired.connectionCount() == 0);
}

// --- In scene files ------------------------------------------------------------------------

TEST(registry_lists_signals_and_methods)
{
    CHECK(Emitter::TYPE.signalCount == 3);
    CHECK(Emitter::TYPE.findSignal(core::hashName("fired")) != nullptr);
    CHECK(Listener::TYPE.findMethod(core::hashName("onFired"))->signature ==
          Emitter::TYPE.findSignal(core::hashName("fired"))->signature);
    CHECK(Listener::TYPE.findMethod(core::hashName("onTouched"))->signature !=
          Emitter::TYPE.findSignal(core::hashName("fired"))->signature);
    CHECK(Listener::TYPE.propertyCount == 1); // DL_FIELD(total) only
}

TEST(scene_connections_are_made_by_the_loader)
{
    SceneWriter w;
    int e = w.addNode("Emitter", "emitter");
    int l = w.addNode("Listener", "listener", e);
    w.connect(e, "fired", l, "onFired");
    w.connect(e, "pinged", l, "onPing");
    TestScene scene("signals_scene", w.bytes());

    SceneTree tree;
    tree.loadScene(scene.data);
    Emitter &emitter = *tree.root()->as<Emitter>();
    Listener &listener = *emitter.getNode<Listener>("listener");
    emitter.fired.emit(7);
    CHECK(listener.total == 7);
    CHECK(emitter.pinged.connectionCount() == 1);

    int used = signals::connectionsUsed();
    tree.unload(); // destroying the scene removes its connections
    CHECK(signals::connectionsUsed() == used - 2);
}

TEST(loader_rejects_bad_connections)
{
    auto rejects = [](SceneWriter &w, const char *part) {
        TestScene scene("signals_bad", w.bytes());
        SceneTree tree;
        try
        {
            tree.loadScene(scene.data);
        }
        catch (const test::Panic &p)
        {
            return p.message.find(part) != std::string::npos;
        }
        return false;
    };
    {
        SceneWriter w;
        int e = w.addNode("Emitter", "emitter");
        int l = w.addNode("Listener", "listener", e);
        w.connect(e, "fired", l, "onTouched");
        CHECK(rejects(w, "take different arguments"));
    }
    {
        SceneWriter w;
        int e = w.addNode("Emitter", "emitter");
        w.connect(e, "nothing", e, "onFired");
        CHECK(rejects(w, "has no signal"));
    }
    {
        SceneWriter w;
        int e = w.addNode("Emitter", "emitter");
        w.connect(e, "fired", 5, "onFired");
        CHECK(rejects(w, "there are 1"));
    }
}

TEST(converter_checks_connections)
{
    const char *good = R"({ "nodes": [
        { "name": "e", "type": "Emitter" },
        { "name": "l", "type": "Listener", "parent": "." } ],
      "connections": [ { "from": ".", "signal": "fired", "to": "l", "method": "onFired" } ] })";
    ConvertResult r = convertScene(good);
    CHECK(r.ok());

    auto errors = [](const char *connections) {
        std::string json = std::string(R"({ "nodes": [
            { "name": "e", "type": "Emitter" },
            { "name": "l", "type": "Listener", "parent": "." } ], "connections": )") + connections + " }";
        std::string all;
        for (const std::string &e : convertScene(json).errors)
            all += e + "\n";
        return all;
    };
    std::string e = errors(R"([ { "from": ".", "signal": "fird", "to": "l", "method": "onFired" } ])");
    CHECK(e.find("Emitter has no signal 'fird' (did you mean 'fired'?)") != std::string::npos);
    e = errors(R"([ { "from": ".", "signal": "fired", "to": "l", "method": "onTouched" } ])");
    CHECK(e.find("signal fired(int) and method onTouched(Emitter&) must take the same arguments") != std::string::npos);
    e = errors(R"([ { "from": "x", "signal": "fired", "to": "l", "method": "onFired" } ])");
    CHECK(e.find("no node 'x'") != std::string::npos);
    e = errors(R"([ { "from": ".", "signal": "fired", "to": "l", "method": "onFired" },
                    { "from": ".", "signal": "fired", "to": "l", "method": "onFired" } ])");
    CHECK(e.find("connected twice") != std::string::npos);
    e = errors(R"([ { "from": ".", "signal": "fired", "to": "l" } ])");
    CHECK(e.find("needs \"method\"") != std::string::npos);
}
