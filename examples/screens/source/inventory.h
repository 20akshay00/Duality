// The inventory (scenes/inventory.scene.json): the start scene, one screen, with three
// buttons that drive the scene stage (duality/nodes/tree/scene_stage.h). Its press count
// shows that it is never reloaded by a swap or a move, or by the level changing.

#pragma once

#include "look.h"

#include "duality/app.h"
#include "duality/nodes/2d/label.h"
#include "duality/nodes/object/node_ref.h"

/// Buttons for the scene stage: swap the two screens, move this scene to the other screen, start
/// the level again on the other screen.
class Inventory : public Node2D
{
    DL_NODE(Inventory, Node2D)

public:
    /// What happened last, and where this scene is.
    NodeRef<Label> status;

    void ready() override
    {
        setLook();
        if (!app::stage().tree(otherScreen()).root()) // at start: the level beside us
            app::stage().changeScene("level", otherScreen());
    }

    void process() override
    {
        const Screen here = app::stage().screenOf(*tree());
        if (presses_ != shownPresses_ || here != shownScreen_)
        {
            shownPresses_ = presses_;
            shownScreen_ = here;
            status->format("%d presses, on the %s screen", presses_, here == Screen::Top ? "top" : "bottom");
        }
    }

    /// The two screens trade scenes, under a fade (both keep running).
    void onSwap()
    {
        presses_++;
        app::stage().swapScreens(Transition::fade(12));
    }

    /// This scene moves to the other screen; the level there is unloaded.
    void onMove()
    {
        presses_++;
        app::stage().moveScene(app::stage().screenOf(*tree()), otherScreen(), Transition::wipe(16, Side::Left));
    }

    /// The level starts again, on the other screen.
    void onLevel()
    {
        presses_++;
        app::stage().changeScene("level", otherScreen(), Transition::fade(12));
    }

private:
    Screen otherScreen() const
    {
        return app::stage().screenOf(*tree()) == Screen::Top ? Screen::Bottom : Screen::Top;
    }

    int presses_ = 0, shownPresses_ = -1;
    Screen shownScreen_ = Screen::Top;
};
