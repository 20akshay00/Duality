// Signals: a node announces something; whoever connected to it reacts
// (Godot's signals, typed). Walkthrough: docs/spawning-signals-collision.html, section 3.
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
// Connections in scene files ("connections": [...]) go through the registry
// (DL_SIGNAL, DL_METHOD in registry.h); there the signal's and the method's
// argument types must match exactly. In code, the compiler also accepts
// conversions (a handler taking Node& for a Signal<Fruit&>).

#pragma once

#include <cstdint>
#include <type_traits>

class Node;

#ifndef DL_CONNECTIONS
#define DL_CONNECTIONS 256
#endif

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
    Node *target;                  // nullptr: a free function
    Connection *prevIn, *nextIn;   // the target node's list
    void (*call)();                // really void (*)(Node *, Args...): see Signal::emit
    bool dead;                     // disconnected during an emit; removed afterwards
};

namespace signals {
int connectionsUsed(); // records in use, of DL_CONNECTIONS
} // namespace signals

// The part of a signal that doesn't depend on the argument types.
class SignalBase
{
public:
    SignalBase() = default;
    ~SignalBase(); // disconnects everything
    SignalBase(const SignalBase &) = delete; // a copy would share the records
    SignalBase &operator=(const SignalBase &) = delete;

    int connectionCount() const;
    void disconnectAll();

protected:
    using Erased = void (*)();
    void connectErased(Node *target, Erased call);
    bool disconnectErased(Node *target, Erased call);
    bool isConnectedErased(const Node *target, Erased call) const;
    void endEmit();

    Connection *first_ = nullptr, *last_ = nullptr;
    uint8_t emitting_ = 0; // nesting depth of emit()
    bool dirty_ = false;   // records were marked dead during an emit

private:
    friend class Node; // ~Node removes the connections aimed at it
    static void disconnectIncoming(Node &target);
    static void remove(Connection *c);
};

template <class... Args>
class Signal : public SignalBase
{
public:
    static constexpr const SignatureInfo *SIGNATURE = &signatureOf<Args...>;

    // A member function of a node: connect<&Catcher::onCaught>(catcher).
    template <auto Method, class T>
    void connect(T *target)
    {
        static_assert(std::is_base_of_v<Node, T>, "connect<&T::method>(target): target must be a node");
        connectErased(target, erase(&callMember<Method, T>));
    }
    // A free function: connect<&onScore>().
    template <auto Function>
    void connect() { connectErased(nullptr, erase(&callFree<Function>)); }

    template <auto Method, class T>
    bool disconnect(T *target) { return disconnectErased(target, erase(&callMember<Method, T>)); }
    template <auto Function>
    bool disconnect() { return disconnectErased(nullptr, erase(&callFree<Function>)); }

    template <auto Method, class T>
    bool isConnected(const T *target) const { return isConnectedErased(target, erase(&callMember<Method, T>)); }
    template <auto Function>
    bool isConnected() const { return isConnectedErased(nullptr, erase(&callFree<Function>)); }

    void emit(Args... args)
    {
        if (!first_)
            return;
        emitting_++;
        Connection *end = last_; // connections added by handlers wait for the next emit
        for (Connection *c = first_;; c = c->nextOut)
        {
            if (!c->dead)
                reinterpret_cast<Call>(c->call)(c->target, args...); // back to its real type
            if (c == end)
                break;
        }
        endEmit();
    }

private:
    using Call = void (*)(Node *, Args...);

    // Converting a function pointer to another function pointer type and back
    // gives the original: so records can hold any signal's handlers.
    static Erased erase(Call call) { return reinterpret_cast<Erased>(call); }

    template <auto Method, class T>
    static void callMember(Node *target, Args... args) { (static_cast<T *>(target)->*Method)(args...); }
    template <auto Function>
    static void callFree(Node *, Args... args) { Function(args...); }
};
