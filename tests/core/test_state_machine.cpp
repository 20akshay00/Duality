// Tests for core/state_machine.h: deferred changes, the pushdown stack, and the starting state. The
// tables dlscript writes from method names are tested in tests/asset_pipeline/test_script_scanner.cpp.

#include "duality/core/state_machine.h"
#include "tests/check.h"

#include <string>

namespace {

enum class Mode : uint8_t { Idle, Walk, Menu, Pause };

// Logs every enter / process / exit, and asks for changes from inside them when told to.
struct Walker
{
    std::string log;
    bool walkFromIdle = false; // Idle's process asks for Walk
    bool menuOnEnter = false;  // Walk's enter asks to push Menu

    void idleProcess()
    {
        log += "pI ";
        if (walkFromIdle)
            machine.change(Mode::Walk);
    }
    void walkEnter()
    {
        log += "+W ";
        if (menuOnEnter)
            machine.push(Mode::Menu);
    }
    void walkProcess() { log += "pW "; }
    void walkExit() { log += "-W "; }
    void menuEnter() { log += "+M "; }
    void menuProcess() { log += "pM "; }
    void menuExit() { log += "-M "; }
    void pauseEnter() { log += "+P "; }
    void pauseExit() { log += "-P "; }

    static constexpr StateEntry<Walker, Mode> STATES[] = {
        {Mode::Walk, &Walker::walkEnter, &Walker::walkProcess, &Walker::walkExit}, // any order
        {Mode::Idle, nullptr, &Walker::idleProcess, nullptr},
        {Mode::Menu, &Walker::menuEnter, &Walker::menuProcess, &Walker::menuExit},
        {Mode::Pause, &Walker::pauseEnter, nullptr, &Walker::pauseExit},
    };
    StateMachine<Walker, Mode, 3> machine;
};

// What dlscript's generated file does for a script (here by hand: Walker isn't one).
constexpr StateTable<Walker, Mode> WALKER_TABLE{Walker::STATES, 4};
[[maybe_unused]] const bool walkerTableWritten = (StateTable<Walker, Mode>::written = &WALKER_TABLE, true);

} // namespace

// dlscript writes the entries in the enum's order; the machine starts in the first.
TEST(state_machine_starts_in_the_first_entry_and_enters_it_on_the_first_process)
{
    Walker w;
    CHECK(w.machine.state() == Mode::Walk && !w.machine.started());
    CHECK(w.log.empty()); // nothing runs before process()
    w.machine.process(w);
    CHECK(w.log == "+W pW " && w.machine.started());
}

TEST(state_machine_starting_state_set_as_a_property_before_the_first_process)
{
    Walker w;
    w.machine.setPropertyValue(Mode::Idle); // what the scene loader does
    CHECK(w.machine.propertyValue() == Mode::Idle);
    w.machine.process(w);
    CHECK(w.log == "pI "); // Walk was never entered or exited
    // Once started, setting it is a change, applied at the next process.
    w.machine.setPropertyValue(Mode::Walk);
    CHECK(w.machine.state() == Mode::Idle);
    w.machine.process(w);
    CHECK(w.log == "pI +W pW " && w.machine.state() == Mode::Walk);
}

TEST(state_machine_changes_wait_for_process)
{
    Walker w;
    w.machine.setPropertyValue(Mode::Idle);
    w.machine.process(w);
    w.log.clear();
    // Asked for from outside (a signal handler): nothing happens until process().
    w.machine.change(Mode::Walk);
    CHECK(w.machine.state() == Mode::Idle && w.log.empty());
    w.machine.process(w);
    CHECK(w.log == "+W pW "); // applied before the state's process: the new state runs this frame
}

TEST(state_machine_change_asked_by_a_states_process_applies_after_it)
{
    Walker w;
    w.machine.setPropertyValue(Mode::Idle);
    w.walkFromIdle = true;
    w.machine.process(w);
    // Idle's process ran to its end, then the change: Walk is entered but its process waits a frame.
    CHECK(w.log == "pI +W " && w.machine.state() == Mode::Walk);
    w.log.clear();
    w.machine.process(w);
    CHECK(w.log == "pW ");
}

TEST(state_machine_changes_queued_by_an_enter_apply_in_the_same_process)
{
    Walker w;
    w.machine.setPropertyValue(Mode::Idle);
    w.menuOnEnter = true;
    w.machine.change(Mode::Walk);
    w.machine.process(w);
    CHECK(w.log == "+W +M pM "); // Idle's process never ran: the change came first
    CHECK(w.machine.depth() == 2 && w.machine.state() == Mode::Menu && w.machine.stateBelow(1) == Mode::Walk);
}

TEST(state_machine_queued_changes_apply_in_order)
{
    Walker w;
    w.machine.process(w); // in Walk
    w.log.clear();
    w.machine.change(Mode::Idle);
    w.machine.change(Mode::Walk);
    w.machine.process(w);
    CHECK(w.log == "-W +W pW "); // Idle had no enter or exit; both changes ran
}

TEST(state_machine_push_keeps_the_state_below_and_pop_returns_to_it)
{
    Walker w;
    w.machine.process(w); // Walk
    w.log.clear();
    w.machine.push(Mode::Menu);
    w.machine.process(w);
    CHECK(w.log == "+M pM "); // Walk not exited
    CHECK(w.machine.depth() == 2);
    w.machine.push(Mode::Pause);
    w.machine.process(w);
    CHECK(w.machine.depth() == 3 && w.machine.state() == Mode::Pause && w.machine.stateBelow(2) == Mode::Walk);
    w.log.clear();
    w.machine.pop();
    w.machine.pop();
    w.machine.process(w);
    CHECK(w.log == "-P -M pW "); // back in Walk, not entered again
    CHECK(w.machine.depth() == 1 && w.machine.state() == Mode::Walk);
    // A change replaces only the top.
    w.machine.push(Mode::Menu);
    w.machine.process(w);
    w.log.clear();
    w.machine.change(Mode::Pause);
    w.machine.process(w);
    CHECK(w.log == "-M +P "); // Pause has no process; Walk below doesn't run
    CHECK(w.machine.stateBelow(1) == Mode::Walk);
}

TEST(state_machine_panics_on_misuse)
{
    Walker w;
    w.machine.process(w);
    w.machine.pop();
    CHECK_PANICS(w.machine.process(w)); // nothing below the only state

    Walker full;
    full.machine.process(full);
    full.machine.push(Mode::Menu);
    full.machine.push(Mode::Pause);
    full.machine.push(Mode::Idle);
    CHECK_PANICS(full.machine.process(full)); // a fourth state on a stack of 3

    Walker busy;
    for (int i = 0; i < 4; i++)
        busy.machine.change(Mode::Idle);
    CHECK_PANICS(busy.machine.change(Mode::Idle)); // the queue holds 4

    Walker lost;
    CHECK_PANICS(lost.machine.setPropertyValue(Mode(9))); // not in the table
}

namespace {
enum class Unwritten : uint8_t { A, B };
struct Stranger
{
    StateMachine<Stranger, Unwritten> machine; // no table: dlscript never saw it
};
} // namespace

TEST(state_machine_without_a_table_says_so)
{
    Stranger s;
    try
    {
        (void)s.machine.state();
        CHECK(false);
    }
    catch (const test::Panic &p)
    {
        // The message names the owner and the enum, and what dlscript needs.
        CHECK(p.message.find("Stranger") != std::string::npos && p.message.find("Unwritten") != std::string::npos);
        CHECK(p.message.find("file scope") != std::string::npos);
    }
}
