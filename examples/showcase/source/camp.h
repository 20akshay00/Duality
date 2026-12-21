// Camp (scenes/camp.scene.json, the bottom screen; not in the hub: `run pc camp`, `build
// START_SCENE=camp`): an RPG's camp menu in nested windows (F11). The party window stays shown; choosing
// a member opens the command window over it, and Skills opens a third. Each window is a focus scope:
// the d-pad stays inside the last one opened, B closes it and the focus goes back to the entry that
// opened it. The windows are the states of a pushdown StateMachine (F12a): a window's state shows it
// on entering and hides it on exiting, opening a window pushes its state and backing out pops it.

#pragma once

#include "look.h"

#include "duality/core/input/input.h"
#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/gui/button.h"
#include "duality/nodes/gui/control.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/nodes/tree/scene_tree.h"

#include <cstring>

/// Which camp window is open on top.
enum class CampWindow
{
    /// Only the party window: choosing a member.
    Party,
    /// The command window over the party window.
    Commands,
    /// The skill window over the command window.
    Skills,
};

/// The camp menu: opens the windows and reports what was chosen.
class Camp : public Node2D
{
    DL_NODE(Camp, Node2D)

public:
    /// The party window (always shown).
    NodeRef<Control> party;
    /// The command window, a focus scope opened over the party window.
    NodeRef<Control> commands;
    /// The skill window, a focus scope opened over the command window.
    NodeRef<Control> skills;
    /// The line naming what was chosen.
    NodeRef<Label> report;
    /// The open windows, a stack of up to three.
    StateMachine<Camp, CampWindow, 3> windows;

    /// The name of the control with the focus, for replays (--print .:focused).
    const char *focused = "";
    /// How many skills were cast.
    int casts = 0;

    void ready() override
    {
        setLook(rgb15(3, 4, 7));
        connectButtons<&Camp::onMember>(*party);
        connectButtons<&Camp::onCommand>(*commands);
        connectButtons<&Camp::onSkill>(*skills);
        // B backs out one window: the state pops, and its exit hides the window.
        for (Control *window : {commands.get(), skills.get()})
        {
            window->closeOnCancel = false;
            window->cancelled.connect<&Camp::backOut>(this);
        }
    }

    void process() override
    {
        if (input::pressed("back"))
        {
            backToHub();
            return;
        }
        windows.process(*this);
        const Control *f = tree()->gui().focus();
        focused = f ? f->name() : "";
    }

private:
    template <void (Camp::*Handler)()>
    void connectButtons(Control &window)
    {
        for (Node &child : window.children())
            if (Button *b = child.as<Button>())
                b->pressed.connect<Handler>(this);
    }

    // The button pressed has the focus (A presses the focused one; a tap focuses first).
    const char *pressedName() const
    {
        const Control *c = tree()->gui().focus();
        return c ? c->name() : "";
    }

    // The windows' states, found by name (commandsEnter: CampWindow::Commands's Enter). Showing a
    // window opens its focus scope (the focus moves into it); hiding it closes the scope and gives
    // the focus back to the entry that opened it. Party has no methods: nothing to do.
    void commandsEnter() { commands->visible = true; }
    void commandsExit() { commands->visible = false; }
    void skillsEnter() { skills->visible = true; }
    void skillsExit() { skills->visible = false; }

    void backOut() { windows.pop(); }

    void onMember()
    {
        member_ = pressedName();
        report->format("%s: what now?", member_);
        windows.push(CampWindow::Commands);
    }

    void onCommand()
    {
        const char *command = pressedName();
        if (std::strcmp(command, "Skills") == 0)
        {
            windows.push(CampWindow::Skills);
            return;
        }
        report->format("%s: %s", member_, command);
        windows.pop();
    }

    void onSkill()
    {
        casts++;
        report->format("%s casts %s", member_, pressedName());
        windows.pop(); // both close in one frame: the focus goes back to the member
        windows.pop();
    }

    const char *member_ = "";
};
