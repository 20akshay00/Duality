// Nightwalk's root (scenes/nightwalk.scene.json, the bottom screen; not in the hub: `run pc nightwalk`, `build
// START_SCENE=nightwalk`): pausing and slow motion. Its processMode is Always, so it hears the
// button that closes the menu; the World under it is Pausable and the Menu is WhenPaused.

#pragma once

#include "look.h"

#include "duality/core/input/input.h"
#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/gui/control.h"
#include "duality/nodes/object/node_ref.h"

/// Opens and closes the pause menu, and answers its buttons.
class NightwalkMenu : public Node2D
{
    DL_NODE(NightwalkMenu, Node2D)

public:
    /// The pause menu: a focus scope whose processMode is WhenPaused.
    NodeRef<Control> menu;
    /// The Speed button's text.
    NodeRef<Label> speed;

    void ready() override { setLook(rgb15(1, 1, 4)); }

    void process() override
    {
        if (input::pressed("pause"))
            setPaused(!app::stage().paused());
    }

    /// Resume, or B in the menu.
    void onResume() { setPaused(false); }
    /// Speed: normal, half, a quarter.
    void onSpeed()
    {
        const int slower = app::stage().slowMotion() * 2;
        app::stage().setSlowMotion(slower > 4 ? 1 : slower);
        speed->setText(slower == 2 ? "Speed: 1/2" : slower == 4 ? "Speed: 1/4" : "Speed: full");
    }
    /// Leave: the pause and the speed belong to the game, so they are put back for the next scene.
    void onLeave()
    {
        app::stage().setPaused(false);
        app::stage().setSlowMotion(1);
        backToHub();
    }

private:
    void setPaused(bool paused)
    {
        menu->visible = paused;
        app::stage().setPaused(paused);
    }
};
