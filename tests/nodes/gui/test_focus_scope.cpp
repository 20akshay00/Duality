// Focus scopes (F11): a submenu shown over a visible menu keeps the d-pad and taps inside it,
// ui_cancel closes it, and the focus goes back to the exact control that opened it.

#include "duality/core/input/input.h"
#include "duality/nodes/gui/button.h"
#include "duality/nodes/gui/control.h"
#include "duality/nodes/servers/gui_input.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/platform/display_state.h"
#include "tests/check.h"

using Key = input::Button;

namespace {

struct Counter : Node
{
    int cancels = 0, presses = 0;
    void cancel() { cancels++; }
    void press() { presses++; }
};

// A party menu on the left (P0 above P1), a command window on the right (C0 above C1), and a
// confirm box below it (Yes): the two windows are scopes, hidden at first. World y 256 is the
// top of the bottom screen.
struct Windows
{
    SceneTree tree;
    Node2D root;
    Button party[2];
    Control command, confirm;
    Button commands[2], yes;
    Counter counter;
    ScreenLayout layout;

    Windows()
    {
        input::resetActions();
        input::setMuted(false);
        input::update({});
        for (int i = 0; i < 2; i++)
        {
            party[i].position = {60, fx12(300 + 30 * i)};
            party[i].size = {64, 16};
            party[i].setName(i == 0 ? "P0" : "P1");
            party[i].pressed.connect<&Counter::press>(&counter);
            root.addChild(party[i]);
        }
        command.focusScope = true;
        command.visible = false;
        root.addChild(command);
        for (int i = 0; i < 2; i++)
        {
            commands[i].position = {180, fx12(300 + 30 * i)};
            commands[i].size = {64, 16};
            command.addChild(commands[i]);
        }
        confirm.focusScope = true;
        confirm.visible = false;
        root.addChild(confirm);
        yes.position = {180, 420};
        yes.size = {64, 16};
        confirm.addChild(yes);
        command.cancelled.connect<&Counter::cancel>(&counter);
        root.addChild(counter);
        tree.setRoot(root);
        tree.propagate();
    }
    ~Windows() { tree.unload(); }

    void frame(const input::RawInput &raw = {})
    {
        input::update(raw);
        tree.gui().update(tree.root(), layout);
        tree.propagate();
    }
    void press(Key b)
    {
        input::RawInput raw;
        raw.buttons = uint32_t(b);
        frame(raw);
        frame();
    }
    void tap(int x, int worldY)
    {
        input::RawInput raw;
        raw.touching = true;
        raw.touchX = x;
        raw.touchY = worldY - 256;
        frame(raw);
        frame();
    }
    // Shown by code during process(): the next frame's GUI pass opens it.
    void show(Control &scope)
    {
        scope.visible = true;
        tree.propagate();
        frame();
    }
    Control *focus() const { return tree.gui().focus(); }
    int open() const { return tree.gui().openScopeCount(); }
};

} // namespace

TEST(opening_a_scope_focuses_inside_it_and_the_dpad_stays_inside)
{
    Windows w;
    w.party[1].grabFocus();
    w.show(w.command);
    CHECK(w.open() == 1 && w.tree.gui().scopeAt(0) == &w.command);
    CHECK(w.focus() == &w.commands[0]);
    w.press(Key::Left); // the party menu is still shown, but outside the scope
    CHECK(w.focus() == &w.commands[0]);
    w.press(Key::Down);
    CHECK(w.focus() == &w.commands[1]);
    w.commands[1].focusNeighbourLeft.setPath("../../P0"); // a hand-set neighbour outside is ignored too
    w.commands[1].focusNeighbourLeft.resolve(w.commands[1]);
    CHECK(w.commands[1].focusNeighbourLeft.get() == &w.party[0]);
    w.press(Key::Left);
    CHECK(w.focus() == &w.commands[1]);
}

TEST(cancel_closes_the_top_scope_and_returns_to_the_exact_opener)
{
    Windows w;
    w.party[1].grabFocus();
    w.show(w.command);
    w.press(Key::Down);
    w.press(Key::B);
    CHECK(w.counter.cancels == 1);
    CHECK(!w.command.visible && w.open() == 0);
    CHECK(w.focus() == &w.party[1]); // not P0, the nearest or first one
    w.press(Key::Up);
    CHECK(w.focus() == &w.party[0]); // the whole tree is reachable again
    w.press(Key::B); // no scope open: nothing
    CHECK(w.counter.cancels == 1 && w.focus() == &w.party[0]);
}

TEST(nested_scopes_close_one_level_at_a_time)
{
    Windows w;
    w.party[1].grabFocus();
    w.show(w.command);
    w.press(Key::Down);
    w.show(w.confirm);
    CHECK(w.open() == 2 && w.focus() == &w.yes);
    w.press(Key::B);
    CHECK(w.open() == 1 && w.focus() == &w.commands[1] && w.counter.cancels == 0);
    w.press(Key::B);
    CHECK(w.open() == 0 && w.focus() == &w.party[1] && w.counter.cancels == 1);
}

TEST(scopes_hidden_together_give_the_focus_to_the_first_opener)
{
    // The confirm box is not inside the command window: they close in stack order.
    Windows w;
    w.party[1].grabFocus();
    w.show(w.command);
    w.press(Key::Down);
    w.show(w.confirm);
    w.confirm.visible = false;
    w.command.visible = false;
    w.tree.propagate();
    w.frame();
    CHECK(w.open() == 0 && w.focus() == &w.party[1]);
}

TEST(taps_outside_the_top_scope_reach_nothing)
{
    Windows w;
    w.party[1].grabFocus();
    w.show(w.command);
    w.tap(60, 300); // on P0
    CHECK(w.focus() == &w.commands[0] && w.counter.presses == 0);
    w.tap(180, 330); // on C1, inside
    CHECK(w.focus() == &w.commands[1]);
}

TEST(hiding_or_freeing_a_scope_closes_it_and_returns_the_focus)
{
    Windows w;
    w.party[1].grabFocus();
    w.show(w.command);
    w.command.visible = false; // hidden by code, as a state's exit does
    w.tree.propagate();
    w.frame();
    CHECK(w.open() == 0 && w.focus() == &w.party[1]);

    w.show(w.command);
    w.root.removeChild(w.command); // freed while open: its focused control leaves first
    CHECK(w.open() == 0 && w.focus() == nullptr);
    w.frame();
    CHECK(w.focus() == &w.party[1]);
    w.root.addChild(w.command);
}

TEST(close_on_cancel_off_leaves_the_choice_to_code)
{
    Windows w;
    w.command.closeOnCancel = false;
    w.party[0].grabFocus();
    w.show(w.command);
    w.press(Key::B);
    CHECK(w.counter.cancels == 1 && w.command.visible && w.open() == 1);
    CHECK(w.focus() == &w.commands[0]);
}

TEST(focus_chosen_by_code_before_opening_stands)
{
    Windows w;
    w.party[0].grabFocus();
    w.command.visible = true;
    w.commands[1].grabFocus(); // in the same frame as show()
    w.tree.propagate();
    w.frame();
    CHECK(w.open() == 1 && w.focus() == &w.commands[1]);
    w.press(Key::B);
    CHECK(w.focus() == &w.party[0]); // the control focused before
}

namespace {
// A control that uses ui_cancel itself while focused, as a Keyboard deletes a letter with B.
struct UsesCancel : Button
{
    bool engineUsesCancel() const override { return true; }
};
} // namespace

TEST(a_focused_control_that_uses_cancel_keeps_the_scope_open)
{
    Windows w;
    UsesCancel field;
    field.position = {180, 360};
    field.size = {64, 16};
    w.command.addChild(field);
    w.party[0].grabFocus();
    w.show(w.command);
    field.grabFocus();
    w.press(Key::B);
    CHECK(w.counter.cancels == 0 && w.open() == 1 && w.focus() == &field);
    w.command.removeChild(field);
}
