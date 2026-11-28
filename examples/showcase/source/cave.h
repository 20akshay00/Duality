// Lantern (scenes/lantern.scene.json): one cave across both screens (a Dual scene, one world).
// The wanderer's lantern is an ellipse window (ScreenWindow, a child of the wanderer): inside
// it nothing is dimmed; outside, both screens are dark (screen::dim) and the murals (the
// front layer) don't show. The fireflies' light is the sprite window, where the murals do.
// Walking down the passage crosses the hinge, and the light crosses with you.

#pragma once

#include "look.h"

#include "duality/core/input/input.h"
#include "duality/nodes/2d/sprite2d.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/render/screen_effects.h"

/// The cave: walks the wanderer (d-pad, or tap the bottom screen to walk there).
class Cave : public Node2D
{
    DL_NODE(Cave, Node2D)

public:
    /// The wanderer (its lantern is its child).
    NodeRef<Sprite2D> wanderer;

    void ready() override
    {
        setLook(rgb15(1, 1, 2));
        for (Engine e : {Engine::Main, Engine::Sub})
            screen::dim(e, 13); // the dark: the lantern's window turns it off inside
        target_ = wanderer->position;
    }

    void process() override
    {
        if (input::pressed("back"))
        {
            backToHub();
            return;
        }
        Vector2 step{0, 0};
        if (input::held("move_left"))
            step.x = -2;
        if (input::held("move_right"))
            step.x = 2;
        if (input::held("move_up"))
            step.y = -2;
        if (input::held("move_down"))
            step.y = 2;
        const input::Touch &touch = input::touch();
        if (touch.held) // the stylus: walk to that point of the bottom screen (world y 256 on)
            target_ = {touch.x, 256 + touch.y};
        if (step.x != 0 || step.y != 0)
            target_ = wanderer->position + step;
        // Towards the target, 2 pixels a frame; the gap between the screens takes as long to cross as
        // its height (it is part of the world, just not shown).
        Vector2 &p = wanderer->position;
        const Vector2 d = target_ - p;
        p.x += d.x > 2 ? 2 : d.x < -2 ? -2 : d.x;
        p.y += d.y > 2 ? 2 : d.y < -2 ? -2 : d.y;
        p.x = p.x < 8 ? fx12(8) : p.x > 248 ? fx12(248) : p.x;
        p.y = p.y < 8 ? fx12(8) : p.y > 440 ? fx12(440) : p.y;
        if (d.x != 0)
            wanderer->scale.x = d.x < 0 ? -1 : 1; // face the way it walks
    }

private:
    Vector2 target_;
};
