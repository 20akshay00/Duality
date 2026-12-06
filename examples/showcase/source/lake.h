// Mirror (scenes/mirror.scene.json): a lake across both screens, the hinge its waterline. The
// bottom screen shows the top's landscape again, upside down (a Background2D scaled -1 in y:
// rotation layers), rippling (a WaveEffect under the reflection), under a translucent water
// sheen (modulate's alpha); the boat's reflection is a translucent, flipped sprite. X turns the world
// over: the screens swap, sliding across the hinge.

#pragma once

#include "look.h"

#include "duality/core/input/input.h"
#include "duality/core/math/scalar/trig.h"
#include "duality/nodes/2d/canvas/sprite2d.h"
#include "duality/nodes/object/node_ref.h"

/// The lake: sails the boat (left / right) and keeps its reflection under it.
class Lake : public Node2D
{
    DL_NODE(Lake, Node2D)

public:
    /// The boat, on the top screen.
    NodeRef<Sprite2D> boat;
    /// Its reflection, on the bottom screen.
    NodeRef<Sprite2D> reflection;

    void ready() override { setLook(rgb15(1, 2, 6)); }

    void process() override
    {
        if (input::pressed("back"))
        {
            backToHub();
            return;
        }
        if (input::pressed("swap"))
            app::stage().swapScreens(Transition::slide(24));
        if (input::held("move_left"))
            boat->position.x -= 1;
        if (input::held("move_right"))
            boat->position.x += 1;
        boat->position.x = boat->position.x < 16 ? fx12(16) : boat->position.x > 240 ? fx12(240) : boat->position.x;
        t_ = (t_ + 300) & 0x7FFF;
        boat->position.y = 176 + sinFx(t_) * 2; // bobbing
        boat->rotation = (sinFx((t_ + 8000) & 0x7FFF) * 500).toInt() & 0x7FFF;
        // The mirror: world y and 448 - y meet at the waterline (y 192 on top, 256 below).
        reflection->position = {boat->position.x, 448 - boat->position.y};
        reflection->rotation = (32768 - boat->rotation) & 0x7FFF;
    }

private:
    int t_ = 0;
};
