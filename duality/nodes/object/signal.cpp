#include "duality/nodes/object/signal.h"

#include "duality/core/assert.h"
#include "duality/nodes/object/node.h"

// --- The record pool -------------------------------------------------------------------
//
// A zero-initialised static array (no constructor, nothing to destroy at exit),
// so global signals in any file can use it during start-up and shutdown.

namespace {

Connection pool[DL_CONNECTIONS];
Connection *freeList = nullptr;
int used = 0;
constinit bool initialised = false;

Connection *allocate()
{
    if (!initialised)
    {
        for (int i = DL_CONNECTIONS - 1; i >= 0; i--)
        {
            pool[i].nextOut = freeList; // free records are chained through nextOut
            freeList = &pool[i];
        }
        initialised = true;
    }
    DL_ASSERT(freeList, "signals: all %d connections in use (Project Settings > Engine limits > Signal connections)", DL_CONNECTIONS);
    Connection *c = freeList;
    freeList = c->nextOut;
    used++;
    *c = Connection{};
    return c;
}

void release(Connection *c)
{
    c->nextOut = freeList;
    freeList = c;
    used--;
}

} // namespace

int signals::connectionsUsed() { return used; }

// --- Connecting --------------------------------------------------------------------------

SignalBase::~SignalBase() { disconnectAll(); }

int SignalBase::connectionCount() const
{
    int n = 0;
    for (const Connection *c = first_; c; c = c->nextOut)
        n += !c->dead;
    return n;
}

void SignalBase::connectErased(Node *target, Erased call)
{
    DL_ASSERT(!isConnectedErased(target, call), "signal: this handler is already connected%s%s%s",
              target ? " (node '" : "", target ? target->name() : "", target ? "')" : "");
    Connection *c = allocate();
    c->signal = this;
    c->target = target;
    c->call = call;

    // Append to the signal's list: handlers run in connection order.
    c->prevOut = last_;
    (last_ ? last_->nextOut : first_) = c;
    last_ = c;

    // Push onto the target's list (order doesn't matter there).
    if (target)
    {
        c->nextIn = target->incoming_;
        if (target->incoming_)
            target->incoming_->prevIn = c;
        target->incoming_ = c;
    }
}

Connection *SignalBase::connectWaiterErased(Connection **link, Erased call)
{
    Connection *c = allocate();
    c->signal = this;
    c->waiter = true;
    c->waiterLink = link;
    c->call = call;
    c->prevOut = last_;
    (last_ ? last_->nextOut : first_) = c;
    last_ = c;
    *link = c;
    return c;
}

void SignalBase::disconnectWaiter(Connection *c)
{
    if (c->waiterLink)
        *c->waiterLink = nullptr; // the waiting side may be gone before the record is removed
    c->waiterLink = nullptr;
    SignalBase &s = *c->signal;
    if (s.emitting_)
    {
        c->dead = true; // the emit loop may be standing on it
        s.dirty_ = true;
    }
    else
        remove(c);
}

bool SignalBase::isConnectedErased(const Node *target, Erased call) const
{
    for (const Connection *c = first_; c; c = c->nextOut)
        if (!c->dead && !c->waiter && c->target == target && c->call == call)
            return true;
    return false;
}

bool SignalBase::disconnectErased(Node *target, Erased call)
{
    for (Connection *c = first_; c; c = c->nextOut)
        if (!c->dead && !c->waiter && c->target == target && c->call == call)
        {
            if (emitting_)
            {
                c->dead = true; // the emit loop may be standing on it
                dirty_ = true;
            }
            else
                remove(c);
            return true;
        }
    return false;
}

void SignalBase::disconnectAll()
{
    DL_ASSERT(!emitting_, "signal: disconnectAll (or destroying the signal) during its own emit");
    while (first_)
        remove(first_);
}

void SignalBase::endEmit()
{
    if (--emitting_ > 0 || !dirty_)
        return;
    dirty_ = false;
    for (Connection *c = first_; c;)
    {
        Connection *next = c->nextOut;
        if (c->dead)
            remove(c);
        c = next;
    }
}

// Unlinks a record from both of its lists and returns it to the pool.
void SignalBase::remove(Connection *c)
{
    SignalBase &s = *c->signal;
    (c->prevOut ? c->prevOut->nextOut : s.first_) = c->nextOut;
    (c->nextOut ? c->nextOut->prevOut : s.last_) = c->prevOut;
    if (c->waiter)
    {
        if (c->waiterLink)
            *c->waiterLink = nullptr; // tell the waiting side its connection is gone
    }
    else if (c->target)
    {
        (c->prevIn ? c->prevIn->nextIn : c->target->incoming_) = c->nextIn;
        if (c->nextIn)
            c->nextIn->prevIn = c->prevIn;
    }
    release(c);
}

void SignalBase::disconnectIncoming(Node &target)
{
    while (Connection *c = target.incoming_)
    {
        DL_ASSERT(!c->signal->emitting_, "node '%s' destroyed while a signal connected to it is emitting",
                  target.name());
        remove(c);
    }
}
