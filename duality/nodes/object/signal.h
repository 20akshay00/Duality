// Signals: a node announces something; whoever connected to it reacts
// (Godot's signals, typed). Walkthrough: docs/learning/spawning-signals-collision.html, section 3.
//
//     class Fruit : public Node2D {
//     public:
//         Signal<Fruit &> caught;                     // the argument types are part of the type
//     };
//     fruit->caught.connect<&Catcher::onCaught>(this); // checked by the compiler
//     caught.emit(*this);                             // calls Catcher::onCaught(Fruit&)
//
// Handlers are member functions of nodes (connect<&T::method>(node)) or free
// functions (connect<&function>()). The emitter doesn't know who listens; a
// global Signal (or one on the game's root node) serves as an event bus.
//
// Storage and lifetime:
//   - A connection is a record from one fixed pool (DL_CONNECTIONS, default 256);
//     a full pool panics. No heap, no std::function: the record holds the target
//     and a small function generated per handler (template<auto>) that calls it.
//   - Each record is in two lists: its signal's (outgoing) and its target node's
//     (incoming). Destroying the signal (with the node it belongs to) or the
//     target node removes the record, so emit never calls a destroyed node.
//   - Emitting calls handlers in the order they were connected; handlers
//     connected during an emit are first called by the next one. A handler that
//     disconnects during an emit only marks the record; it is removed after.
//     (No node is destroyed during an emit: queueFree waits for the frame's end.)
//
// A coroutine's `co_await signal` (nodes/tree/coroutine.h) is a waiter connection: no target node,
// a pointer back to the waiting side's Connection* instead, cleared when the connection ends for any
// reason (fired, the signal destroyed), so the waiting side never holds a released record.
//
// Connections in scene files ("connections": [...]) go through the registry
// (DL_SIGNAL, DL_METHOD in registry.h); there the signal's and the method's
// argument types must match exactly. In code, the compiler also accepts
// conversions (a handler taking Node& for a Signal<Fruit&>).

#pragma once

#include "duality/core/memory/engine_limits.h" // DL_CONNECTIONS

#include <cstdint>
#include <type_traits>

/// @page Signals
/// A node announces that something happened; whoever connected to the signal reacts.
///
/// A signal is a member `Signal<Args...>`, typed by what it passes along. Handlers are member
/// functions of nodes, or free functions:
///
///     class Fruit : public Node2D {
///     public:
///         Signal<Fruit &> caught;                      // passes the fruit along
///     };
///
///     fruit->caught.connect<&Catcher::onCaught>(this);  // Catcher::onCaught(Fruit &) is called
///     caught.emit(*this);                              // in Fruit: calls every handler
///
/// The compiler checks that a handler takes the signal's arguments. The emitter doesn't know
/// who listens; a global Signal (or one on the game's root node) serves as an event bus.
///
/// Handlers run in the order they were connected. A connection ends by itself when the signal's
/// node or the handler's node is destroyed, so emit never calls a destroyed node. A handler
/// connected during an emit is first called by the next one.
///
/// Connections in scene files (the editor's Signals panel) need the signal and the method
/// registered (DL_SIGNAL, DL_METHOD), with exactly matching argument types.
///
/// Limit: 256 connections in all (raise it in Project Settings > Engine limits); more panics.

class Node;

// The identity of an argument list: one object per list, compared by address.
// name() is for messages (the compiler's spelling of the types).
struct SignatureInfo
{
    const char *(*name)();
};

namespace signals::detail {
template <class... Args>
const char *signatureName() { return __PRETTY_FUNCTION__; } // "... [with Args = {Fruit&}]"
} // namespace signals::detail

template <class... Args>
inline constexpr SignatureInfo signatureOf{&signals::detail::signatureName<Args...>};

class SignalBase;

// One connection. Plain data so the pool is a zero-initialised static array.
struct Connection
{
    SignalBase *signal;
    Connection *prevOut, *nextOut; // the signal's list
    union
    {
        Node *target;            // a handler: nullptr for a free function
        Connection **waiterLink; // a waiter: the waiting side's pointer to this record (nullptr once ended)
    };
    Connection *prevIn, *nextIn; // the target node's list (handlers on a node only)
    void (*call)();              // really void (*)(Connection &, Args...): see Signal::emit
    bool dead;                   // disconnected during an emit; removed afterwards
    bool waiter;                 // a co_await's one-shot connection (waiterLink, not target)
};

namespace signals {
/// The number of connections in use, of DL_CONNECTIONS (default 256).
int connectionsUsed();
} // namespace signals

// The part of a signal that doesn't depend on the argument types.
class SignalBase
{
public:
    SignalBase() = default;
    ~SignalBase(); // disconnects everything
    SignalBase(const SignalBase &) = delete; // a copy would share the records
    SignalBase &operator=(const SignalBase &) = delete;

    /// The number of handlers connected to this signal.
    int connectionCount() const;
    /// Disconnects every handler from this signal.
    void disconnectAll();

    // Ends a waiter connection (connectWaiter): clears its link at once; safe during an emit.
    static void disconnectWaiter(Connection *c);

protected:
    using Erased = void (*)();
    void connectErased(Node *target, Erased call);
    bool disconnectErased(Node *target, Erased call);
    bool isConnectedErased(const Node *target, Erased call) const;
    void endEmit();
    Connection *connectWaiterErased(Connection **link, Erased call);

    Connection *first_ = nullptr, *last_ = nullptr;
    uint8_t emitting_ = 0; // nesting depth of emit()
    bool dirty_ = false;   // records were marked dead during an emit

private:
    friend class Node; // ~Node removes the connections aimed at it
    static void disconnectIncoming(Node &target);
    static void remove(Connection *c);
};

/// A signal passing values of the types `Args` (none: `Signal<>`) to its handlers.
///
/// A signal also has connectionCount() and disconnectAll() (from SignalBase).
template <class... Args>
class Signal : public SignalBase
{
public:
    static constexpr const SignatureInfo *SIGNATURE = &signatureOf<Args...>;

    /// Connects a member function of a node: `connect<&Catcher::onCaught>(this)` calls
    /// `this->onCaught(args...)` on every emit.
    ///
    /// The method takes the signal's argument types (or ones they convert to).
    template <auto Method, class T>
    void connect(T *target)
    {
        static_assert(std::is_base_of_v<Node, T>, "connect<&T::method>(target): target must be a node");
        connectErased(target, erase(&callMember<Method, T>));
    }
    /// Connects a free function: `connect<&onScore>()` calls `onScore(args...)` on every emit.
    template <auto Function>
    void connect() { connectErased(nullptr, erase(&callFree<Function>)); }

    /// Disconnects a member function connected with connect<&T::method>(target); false if it
    /// wasn't connected. Safe during an emit.
    template <auto Method, class T>
    bool disconnect(T *target) { return disconnectErased(target, erase(&callMember<Method, T>)); }
    /// Disconnects a free function; false if it wasn't connected.
    template <auto Function>
    bool disconnect() { return disconnectErased(nullptr, erase(&callFree<Function>)); }

    /// True if `target`'s method is connected to this signal.
    template <auto Method, class T>
    bool isConnected(const T *target) const { return isConnectedErased(target, erase(&callMember<Method, T>)); }
    /// True if the free function is connected to this signal.
    template <auto Function>
    bool isConnected() const { return isConnectedErased(nullptr, erase(&callFree<Function>)); }

    // For co_await (nodes/tree/coroutine.h): a connection that calls `call(connection, args...)`;
    // `*link` holds it and is set to nullptr when it ends. End it early with disconnectWaiter.
    Connection *connectWaiter(Connection **link, void (*call)(Connection &, Args...))
    {
        return connectWaiterErased(link, erase(call));
    }

    /// Calls every connected handler with `args`, in the order they were connected.
    void emit(Args... args)
    {
        if (!first_)
            return;
        emitting_++;
        Connection *end = last_; // connections added by handlers wait for the next emit
        for (Connection *c = first_;; c = c->nextOut)
        {
            if (!c->dead)
                reinterpret_cast<Call>(c->call)(*c, args...); // back to its real type
            if (c == end)
                break;
        }
        endEmit();
    }

private:
    using Call = void (*)(Connection &, Args...);

    // Converting a function pointer to another function pointer type and back
    // gives the original: so records can hold any signal's handlers.
    static Erased erase(Call call) { return reinterpret_cast<Erased>(call); }

    template <auto Method, class T>
    static void callMember(Connection &c, Args... args) { (static_cast<T *>(c.target)->*Method)(args...); }
    template <auto Function>
    static void callFree(Connection &, Args... args) { Function(args...); }
};
