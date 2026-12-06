// The garden (course chapter 7, site/onboarding/layers.md): the top screen. The ground and the
// trunk are a Background2D on the Back layer, the tree's crown one on the Front layer, and the
// sprites' zIndex puts them between the two, so the walker goes under the crown and over the trunk,
// even where it stands behind it. The nodes are in the scene file.
//
// D-pad: walk. A: night or day; a tween takes the ScreenEnvironment's fade down or up, while the
// Ellipse window on the walker keeps a light round it. B: the ghost see-through or solid; when
// see-through, the coins it crosses vanish (it blends with the layer under it, never with a sprite).
// Y: one more lantern on the ground; the third shaped window on a screen is left out.

#pragma once

#include "duality/core/color.h"
#include "duality/core/input/input.h"
#include "duality/nodes/2d/compositor/screen_environment.h"
#include "duality/nodes/2d/drawn/node2d.h"
#include "duality/nodes/2d/drawn/sprite2d.h"
#include "duality/nodes/tree/tween.h"

// How many lanterns stand on the ground, for the report on the other screen.
inline int lanternsShown = 0;
// Whether the ghost is see-through, for the report.
inline bool ghostSeeThrough = false;

/// The scene's root: walks the walker, and switches night, the ghost and the lanterns.
class Garden : public Node2D
{
    DL_NODE(Garden, Node2D)

public:
    static constexpr int LANTERNS = 2;

    void ready() override
    {
        walker_ = getNode<Sprite2D>("Walker");
        ghost_ = getNode<Sprite2D>("Ghost");
        night_ = getNode<ScreenEnvironment>("Night");
        lanterns_[0] = getNode<Node2D>("Lantern2");
        lanterns_[1] = getNode<Node2D>("Lantern3");

        // The ghost drifts back and forth over the coins.
        Tween &drift = createTween().setLoops();
        drift.tweenProperty(*ghost_, "position", Vector2{236, 136}, 180);
        drift.tweenProperty(*ghost_, "position", Vector2{132, 136}, 180);
    }

    void process() override
    {
        Vector2 p = walker_->position + input::vector("left", "right", "up", "down");
        p.x = clamp(p.x, fx12(8), fx12(248));
        p.y = clamp(p.y, fx12(8), fx12(152));
        walker_->position = p;

        if (input::pressed("night"))
        {
            dark_ = !dark_;
            createTween().tweenProperty(*night_, "fade", dark_ ? -12 : 0, 40);
        }
        if (input::pressed("ghost"))
        {
            ghostSeeThrough = !ghostSeeThrough;
            ghost_->modulate = Color(0x7FFF, ghostSeeThrough ? 128 : 255);
        }
        if (input::pressed("lantern"))
        {
            lanternsShown = (lanternsShown + 1) % (LANTERNS + 1);
            for (int i = 0; i < LANTERNS; i++)
                lanterns_[i]->visible = i < lanternsShown;
        }
    }

private:
    static fx12 clamp(fx12 v, fx12 low, fx12 high) { return v < low ? low : v > high ? high : v; }

    Sprite2D *walker_ = nullptr;
    Sprite2D *ghost_ = nullptr;
    ScreenEnvironment *night_ = nullptr;
    Node2D *lanterns_[LANTERNS] = {};
    bool dark_ = false;
};
