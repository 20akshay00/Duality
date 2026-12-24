// Lifts (scenes/lifts.scene.json, the top screen; not in the hub: `run pc lifts`, `build
// START_SCENE=lifts`): platforms that move (E5). Each is a StaticBody2D whose tween moves or turns it; the
// engine carries whoever stands on it and pushes whoever is in its way. The press on the right crushes a
// rider against the ground.

#pragma once

#include "look.h"

#include "duality/core/input/input.h"
#include "duality/nodes/2d/canvas/sprite2d.h"
#include "duality/nodes/2d/physics/character_body2d.h"
#include "duality/nodes/2d/physics/static_body2d.h"
#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/nodes/tree/tween.h"

inline void drawLiftPlank(Canvas &c, int width, int height, uint8_t face)
{
    for (int y = 0; y < height; y++)
        for (int x = 0; x < width; x++)
            c.set(x, y, y == 0 ? WHITE : y == height - 1 || x % 16 == 15 ? INK : face);
}
inline Texture liftPlankTexture = Texture::procedural("lift_plank", 32, 8, [](Canvas &c) { drawLiftPlank(c, 32, 8, GOLD); });
inline Texture liftOneWayTexture =
    Texture::procedural("lift_one_way", 32, 8, [](Canvas &c) { drawLiftPlank(c, 32, 4, CYAN); }); // only its top is solid
inline Texture liftPressTexture = Texture::procedural("lift_press", 32, 16, [](Canvas &c) { drawLiftPlank(c, 32, 16, RED); });
inline Texture liftGroundTexture = Texture::procedural("lift_ground", 32, 16, [](Canvas &c) { drawLiftPlank(c, 32, 16, BROWN); });

/// A platform that travels there and back, or rocks, forever.
class LiftPlatform : public StaticBody2D
{
    DL_NODE(LiftPlatform, StaticBody2D)

public:
    /// How far it goes before it turns back, in pixels.
    Vector2 travel;
    /// How far it turns to each side, in degrees.
    /// @range 0 45 1
    int rock = 0;
    /// One way takes this many frames.
    /// @range 10 600 1
    int frames = 120;

    void ready() override
    {
        const Vector2 from = position;
        if (travel != Vector2{})
            createTween().setLoops().setTrans(Trans::Sine).setEase(Ease::InOut)
                .tweenProperty(*this, "position", from + travel, frames)
                .tweenProperty(*this, "position", from, frames);
        const int angle = rock * 32768 / 360; // binary radians: a full turn is 32768
        if (angle != 0)
            createTween().setLoops().setTrans(Trans::Sine).setEase(Ease::InOut)
                .tweenProperty(*this, "rotation", angle, frames)
                .tweenProperty(*this, "rotation", -angle, frames);
    }
};

/// Stands where it was put, and goes wherever its platform goes.
class LiftPassenger : public CharacterBody2D
{
    DL_NODE(LiftPassenger, CharacterBody2D)

public:
    void process() override
    {
        velocity = {0, velocity.y + fx12(0.25)};
        moveAndSlide();
    }
};

/// Walks and jumps between the platforms; a jump keeps the platform's speed.
class LiftRider : public CharacterBody2D
{
    DL_NODE(LiftRider, CharacterBody2D)

public:
    /// The line of counts at the top.
    NodeRef<Label> report;
    /// How many times the press caught the rider.
    int crushes = 0;

    void ready() override
    {
        setLook(rgb15(3, 3, 6));
        start_ = position;
        showCounts();
    }

    void process() override
    {
        if (input::pressed("back"))
        {
            backToHub();
            return;
        }
        if (crushed())
        {
            crushes++;
            position = start_;
            velocity = {};
            showCounts();
        }
        velocity.x = input::axis("move_left", "move_right") * fx12(1.5);
        if (!isOnFloor())
            velocity.x += platformVelocity().x; // set every frame here, so what the jump kept is added again
        velocity.y += fx12(0.25);
        if (input::pressed("accelerate") && isOnFloor())
            velocity.y = -5;
        moveAndSlide();
    }

private:
    Vector2 start_;
    void showCounts() { report->format("crushed %d", crushes); }
};
