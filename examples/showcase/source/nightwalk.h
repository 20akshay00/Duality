// Nightwalk's world (scenes/nightwalk.scene.json: the World node). A walker, a firefly on a tween, a bell on
// a Timer, sparks and a coroutine: one of each thing a pause holds. The pause
// itself is the root's (nightwalk_menu.h). The public numbers are for replays (--print World:steps).

#pragma once

#include "look.h"

#include "duality/core/input/input.h"
#include "duality/nodes/2d/canvas/sprite2d.h"
#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/object/coroutine.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/nodes/tree/timer.h"
#include "duality/nodes/tree/tween.h"

/// The night: a wanderer pacing under the moon, with a firefly, a bell and a blinking lantern.
class Nightwalk : public Node2D
{
    DL_NODE(Nightwalk, Node2D)

public:
    /// The figure that paces.
    NodeRef<Sprite2D> walker;
    /// The light that drifts to and fro on a tween.
    NodeRef<Sprite2D> firefly;
    /// Rings on its timeout.
    NodeRef<Timer> bell;
    /// The line of counts.
    NodeRef<Label> report;

    /// Pixels walked.
    int steps = 0;
    /// Times the bell rang.
    int bells = 0;
    /// Times the firefly blinked.
    int blinks = 0;

    void ready() override
    {
        createTween()
            .tweenProperty(*firefly, "position", Vector2{206, 88}, 90)
            .setTrans(Trans::Sine)
            .tweenProperty(*firefly, "position", Vector2{50, 104}, 90)
            .setTrans(Trans::Sine)
            .setLoops(0);
        bell->timeout.connect<&Nightwalk::onBell>(this);
        blink();
    }

    void process() override
    {
        steps++;
        // B is a hit-stop here and closes the menu there. This node is paused with the world, so the press
        // that closes the menu never reaches it.
        if (input::pressed("ui_cancel"))
            app::stage().freezeFor(20);
        // To and fro over 160 pixels.
        const int along = steps % 320;
        walker->position.x = fx12(48 + (along < 160 ? along : 320 - along));
        walker->scale.x = along < 160 ? 1 : -1; // facing where it goes
        report->format("steps %d  bells %d  blinks %d", steps, bells, blinks);
    }

private:
    void onBell(Timer &) { bells++; }

    Coroutine blink()
    {
        while (true)
        {
            co_await waitFrames(40);
            firefly->visible = false;
            co_await waitFrames(6);
            firefly->visible = true;
            blinks++;
        }
    }
};
