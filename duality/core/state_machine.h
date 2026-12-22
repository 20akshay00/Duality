// StateMachine: a script's states as an enum, each state's code as methods named after it. The build
// (dlscript, duality/asset_pipeline/source_code/script_scanner.h) finds the methods by name and writes
// the table this class reads; nothing is listed by hand. site/internals/gameplay-helpers.md, "State machines".

#pragma once

#include "duality/core/assert.h"

#include <cstdint>

/// @page StateMachine
/// A script's states (an enemy's guard, chase and return; a menu's open windows) as an enum, with
/// each state's code in methods named after the state. The build finds the methods by their names:
/// you never list them.
///
/// **The naming rule.** For a state `Chase`, the methods are the state's name with a small first
/// letter, then `Enter`, `Process` or `Exit`:
///
///     void chaseEnter();    // runs once, on entering Chase
///     void chaseProcess();  // runs every frame while Chase is the current state
///     void chaseExit();     // runs once, on leaving Chase
///
/// Each is optional (a state with none of them is allowed), takes no arguments, returns void, and
/// is neither `static` nor `const`. They may be private. A state named `ChaseHero` gives
/// `chaseHeroEnter`; one named `CHASE` gives `cHASEEnter`, so name states in PascalCase.
///
///     enum class EnemyState { Guard, Chase, Return };   // at file scope, in the script's header
///
///     class Enemy : public CharacterBody2D
///     {
///         DL_NODE(Enemy, CharacterBody2D)
///     public:
///         /// What it is doing. The scene file picks the state it starts in.
///         StateMachine<Enemy, EnemyState> brain;
///         void process() override { brain.process(*this); }
///     private:
///         void guardProcess() { if (seesPlayer()) brain.change(EnemyState::Chase); }
///         void chaseEnter() { agent->targetNode = hero; }
///         void chaseProcess() { if (lostPlayer()) brain.change(EnemyState::Return); }
///         void returnEnter() { agent->setTarget(post); }
///     };
///
/// The build checks the names and stops with a message naming the method it expected when it
/// finds a likely mistake: `chaseUpdate`, `ChaseEnter` or `chase_enter` instead of `chaseEnter`, a
/// state method that takes arguments, or a method for a state the enum doesn't have.
///
/// **When changes happen.** `change()`, `push()` and `pop()` wait for the owner's next
/// `brain.process(*this)`, which applies them, runs the current state's process, then applies what
/// that asked for. So a state's code never stops halfway because something else changed the state.
/// The first `process()` enters the starting state: the enum's first value, or the one the scene
/// file or the Inspector picks.
///
/// **A stack of states.** `StateMachine<Owner, State, 3>` holds up to 3 states: `push()` puts a
/// state over the current one without exiting it (a pause over play, a submenu over its menu), and
/// `pop()` exits the top state and goes back to the one below without entering it again.
///
/// **Limits.** The enum must be declared at file scope in the same header as the script, the class
/// too, and the member written out as `StateMachine<Class, Enum>` (the build reads the text; an alias
/// hides it). At most 4 changes may wait for one `process()`.
/// Nothing exits the current state when the owner leaves the tree.

// One state's code: the owner's methods run on entering, every frame while it is the current
// state, and on leaving. nullptr for a part the state doesn't have.
template <class Owner, class State>
struct StateEntry
{
    State state;
    void (Owner::*enter)() = nullptr;
    void (Owner::*process)() = nullptr;
    void (Owner::*exit)() = nullptr;
};

// A machine's table: one entry per value of State, in the enum's order. dlscript writes it in the
// script's generated file, in a struct DL_NODE befriends (so state methods may be private), and
// fills `written` at start-up, before any scene loads. Still nullptr at the first use means dlscript
// didn't see the machine: the machine says so, naming Owner and State.
template <class Owner, class State>
struct StateTable
{
    const StateEntry<Owner, State> *entries;
    int count;

    static inline const StateTable *written = nullptr;
};

/// A script's states, each state's code in methods named after it (see the StateMachine page).
template <class Owner, class State, int Depth = 1>
class StateMachine
{
    static_assert(Depth >= 1 && Depth <= 16, "a state stack holds 1 to 16 states");

public:
    using Entry = StateEntry<Owner, State>;
    using PropertyValue = State; // the registry's hook: the machine is an enum property

    /// The current state: the top of the stack.
    State state() const { return top().state; }
    /// How many states are on the stack (1 for a machine without pushes).
    int depth() const { return depth_; }
    /// The state `level` places down from the top (0: the current state).
    State stateBelow(int level) const
    {
        DL_ASSERT(level >= 0 && level < depth_, "state machine: no state %d below the top of %d", level, depth_);
        return (level == 0 ? top() : *stack_[depth_ - 1 - level]).state;
    }
    /// Whether process() has entered the starting state yet.
    bool started() const { return started_; }

    /// Replaces the current state: exits it, enters `next`. Applied at the owner's next process().
    void change(State next) { queue(Op::Change, next); }
    /// Puts `next` over the current state, which stays on the stack without being exited.
    void push(State next)
    {
        static_assert(Depth > 1, "push() needs a stack of states: StateMachine<Owner, State, DEPTH> with DEPTH > 1");
        queue(Op::Push, next);
    }
    /// Exits the current state and goes back to the one below (not entered again).
    void pop()
    {
        static_assert(Depth > 1, "pop() needs a stack of states: StateMachine<Owner, State, DEPTH> with DEPTH > 1");
        queue(Op::Pop, state());
    }

    /// Call once a frame from the owner's process(): enters the starting state the first time,
    /// applies the waiting changes, runs the current state's process, then applies what it asked.
    void process(Owner &owner)
    {
        if (!started_)
        {
            started_ = true;
            stack_[0] = &top();
            run(owner, stack_[0]->enter);
        }
        apply(owner);
        run(owner, stack_[depth_ - 1]->process);
        apply(owner);
    }

    // The registry's hook. Before the first process() the value is the starting state.
    State propertyValue() const { return state(); }
    void setPropertyValue(State s)
    {
        if (started_)
            change(s);
        else
            stack_[0] = &find(s);
    }

private:
    enum class Op : uint8_t
    {
        Change,
        Push,
        Pop,
    };
    struct Pending
    {
        Op op;
        State state;
    };
    static constexpr int QUEUE = 4;

    // The table dlscript wrote for this owner and enum (StateTable above).
    static const StateTable<Owner, State> &table()
    {
        const StateTable<Owner, State> *t = StateTable<Owner, State>::written;
        DL_ASSERT(t, "%s: no state table. dlscript writes it when the enum and the class are at file scope in "
                     "the script's header and the member is written StateMachine<Class, Enum> (not an alias)",
                  __PRETTY_FUNCTION__);
        return *t;
    }

    // The current state's entry; before the start with nothing set, the enum's first value.
    const Entry &top() const { return stack_[depth_ - 1] ? *stack_[depth_ - 1] : table().entries[0]; }

    void queue(Op op, State s)
    {
        DL_ASSERT(queued_ < QUEUE, "state machine: more than %d changes asked for before the next process()",
                  QUEUE);
        pending_[queued_++] = {op, s};
    }

    static const Entry &find(State s)
    {
        const StateTable<Owner, State> &t = table();
        for (int i = 0; i < t.count; i++)
            if (t.entries[i].state == s)
                return t.entries[i];
        DL_PANIC("state machine: %d is not a value of its State enum", int(s));
    }

    static void run(Owner &owner, void (Owner::*part)())
    {
        if (part)
            (owner.*part)();
    }

    // Applies the queue in order. An enter or exit may queue more; they're applied in the same
    // loop. A change chain that never settles panics instead of hanging.
    void apply(Owner &owner)
    {
        int applied = 0;
        while (queued_ > 0)
        {
            DL_ASSERT(++applied <= 16, "state machine: 16 changes in one process(): states change in a loop");
            const Pending p = pending_[0];
            for (int i = 1; i < queued_; i++)
                pending_[i - 1] = pending_[i];
            queued_--;
            switch (p.op)
            {
            case Op::Change:
            {
                const Entry &next = find(p.state);
                run(owner, stack_[depth_ - 1]->exit);
                stack_[depth_ - 1] = &next;
                run(owner, next.enter);
                break;
            }
            case Op::Push:
            {
                DL_ASSERT(depth_ < Depth, "state machine: push(%d) on a full stack of %d", int(p.state), Depth);
                const Entry &next = find(p.state);
                stack_[depth_++] = &next;
                run(owner, next.enter);
                break;
            }
            case Op::Pop:
                DL_ASSERT(depth_ > 1, "state machine: pop() with one state on the stack");
                run(owner, stack_[depth_ - 1]->exit);
                depth_--;
                break;
            }
        }
    }

    uint8_t depth_ = 1;
    uint8_t queued_ = 0;
    bool started_ = false;
    const Entry *stack_[Depth] = {};
    Pending pending_[QUEUE] = {};
};
