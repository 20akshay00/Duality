// Camp (scenes/camp.scene.json, the bottom screen; not in the hub: `run pc camp`, `build
// START_SCENE=camp`): an RPG's camp menu in nested windows (F11). The party window stays shown; choosing
// a member opens the command window over it, and Skills opens a third. Each window is a focus scope:
// the d-pad stays inside the last one opened, B closes it and the focus goes back to the entry that
// opened it.

#pragma once

#include "look.h"

#include "duality/core/input/input.h"
#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/gui/button.h"
#include "duality/nodes/gui/control.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/nodes/tree/scene_tree.h"

#include <cstring>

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
    }

    void process() override
    {
        if (input::pressed("back"))
        {
            backToHub();
            return;
        }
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

    void onMember()
    {
        member_ = pressedName();
        report->format("%s: what now?", member_);
        commands->visible = true; // opens its scope: the focus moves to Attack
    }

    void onCommand()
    {
        const char *command = pressedName();
        if (std::strcmp(command, "Skills") == 0)
        {
            skills->visible = true;
            return;
        }
        report->format("%s: %s", member_, command);
        commands->visible = false; // closes: the focus goes back to the member
    }

    void onSkill()
    {
        casts++;
        report->format("%s casts %s", member_, pressedName());
        skills->visible = false; // both close in one frame: the focus goes back to the member
        commands->visible = false;
    }

    const char *member_ = "";
};
