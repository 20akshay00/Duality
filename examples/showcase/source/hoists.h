// Hoists (scenes/hoists.scene.json, the top screen; not in the hub: `run pc hoists`): the lifts scene in 3D
// (E5b). Each platform is a StaticBody3D whose tween or script moves or turns it; the engine carries whoever
// stands on it and pushes whoever is in its way. The press on the right crushes a rider against the ground.

#pragma once

#include "look.h"

#include "duality/core/input/input.h"
#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/3d/physics/character_body3d.h"
#include "duality/nodes/3d/physics/static_body3d.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/nodes/tree/tween.h"

/// A platform that travels there and back, rocks, or spins, forever.
class HoistPlatform : public StaticBody3D
{
    DL_NODE(HoistPlatform, StaticBody3D)

public:
    /// How far it goes before it turns back, in metres.
    Vector3 travel;
    /// How far it leans to each side, in degrees.
    /// @range 0 40 1
    int rock = 0;
    /// How far it turns each frame, in 32768ths of a full turn.
    /// @range 0 500 1
    int spin = 0;
    /// One way takes this many frames.
    /// @range 10 600 1
    int frames = 120;

    void ready() override
    {
        const Vector3 from = position;
        if (travel != Vector3{})
            createTween().setLoops().setTrans(Trans::Sine).setEase(Ease::InOut)
                .tweenProperty(*this, "position", from + travel, frames)
                .tweenProperty(*this, "position", from, frames);
        const int angle = rock * 32768 / 360; // binary radians: a full turn is 32768
        if (angle != 0)
            createTween().setLoops().setTrans(Trans::Sine).setEase(Ease::InOut)
                .tweenProperty(*this, "rotation", EulerAngles{0, 0, angle}, frames)
                .tweenProperty(*this, "rotation", EulerAngles{0, 0, -angle}, frames);
    }

    void process() override { rotation.y = (rotation.y + spin) & 0x7FFF; }
};

/// Stands where it was put, and goes wherever its platform goes.
class HoistPassenger : public CharacterBody3D
{
    DL_NODE(HoistPassenger, CharacterBody3D)

public:
    void process() override
    {
        velocity = {0, velocity.y - fx12(0.0055), 0};
        moveAndSlide();
    }
};

/// Walks and jumps between the platforms; a jump keeps the platform's speed.
class HoistRider : public CharacterBody3D
{
    DL_NODE(HoistRider, CharacterBody3D)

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
            showCounts();
        }
        if (crushed() || position.y < -4) // or off the edge
        {
            position = start_;
            velocity = {};
        }
        const Vector2 walk = input::vector("move_left", "move_right", "move_up", "move_down") * fx12(0.06);
        velocity.x = walk.x;
        velocity.z = walk.y;
        if (!isOnFloor()) // set every frame here, so what the jump kept is added again
            velocity += Vector3{platformVelocity().x, 0, platformVelocity().z};
        velocity.y -= fx12(0.0055);
        if (input::pressed("accelerate") && isOnFloor())
            velocity.y = 0.12;
        moveAndSlide();
    }

private:
    Vector3 start_;
    void showCounts() { report->format("crushed %d", crushes); }
};