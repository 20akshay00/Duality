// Drift (scenes/drift.scene.json, the top screen): the track as a floor in perspective
// (PerspectiveEffect), the camera riding behind the car. A turns the throttle, B brakes,
// left and right steer, R boosts, and while boosting everything smears (the echo: display
// capture). The car slides wide in corners: its velocity follows its heading with a lag.
// X swaps the screens (the radar comes up), sliding across the hinge.

#pragma once

#include "look.h"
#include "track.h"

#include "duality/core/input/input.h"
#include "duality/core/math/scalar/trig.h"
#include "duality/nodes/2d/compositor/perspective_effect.h"
#include "duality/nodes/2d/compositor/screen_environment.h"
#include "duality/nodes/2d/drawn/label.h"
#include "duality/nodes/2d/drawn/sprite2d.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/nodes/tree/scene_tree.h"

/// The driver: the car's handling, the camera, the laps.
class Driver : public Node2D
{
    DL_NODE(Driver, Node2D)

public:
    /// The floor's camera.
    NodeRef<PerspectiveEffect> camera;
    /// The car (drawn at the bottom of the screen; it leans into turns).
    NodeRef<Sprite2D> car;
    /// Speed and laps.
    NodeRef<Label> hud;
    /// The screen's look: its echo smears everything while boosting.
    NodeRef<ScreenEnvironment> look;

    void ready() override
    {
        setLook(rgb15(6, 18, 8)); // past the track's edge: grass
        carPosition = {220, 416};
        carHeading = 8192;
        carSpeed = 0;
        velocity_ = {0, 0};
    }

    void process() override
    {
        if (input::pressed("back"))
        {
            backToHub();
            return;
        }
        if (input::pressed("swap"))
            app::stage().swapScreens(Transition::slide(20));

        // Throttle, brake, boost; slower off the road.
        const bool boosting = input::held("boost") && input::held("accelerate");
        const fx12 top = !onRoad(carPosition) ? fx12(1) : boosting ? fx12(5) : fx12(3);
        if (input::held("accelerate"))
            carSpeed += fx12::fromRaw(300);
        if (input::held("brake"))
            carSpeed -= fx12::fromRaw(500);
        carSpeed = carSpeed - carSpeed / 64; // friction
        carSpeed = std::clamp(carSpeed, fx12(0), top);

        // Steering, sharper at speed; the car leans.
        int steer = 0;
        if (input::held("move_left"))
            steer = -1;
        if (input::held("move_right"))
            steer = 1;
        carHeading = (carHeading + steer * (120 + (carSpeed * 60).toInt())) & 0x7FFF;
        lean_ += (steer * 1800 - lean_) / 6;
        car->rotation = lean_ & 0x7FFF;

        // The velocity turns towards the heading a little each frame: the slide.
        const Vector2 forward{sinFx(carHeading), -cosFx(carHeading)};
        velocity_ += (forward * carSpeed - velocity_) / 8;
        carPosition += velocity_;
        carPosition.x = std::clamp(carPosition.x, fx12(0), fx12(511));
        carPosition.y = std::clamp(carPosition.y, fx12(0), fx12(511));

        // The camera rides behind the car, looking where it looks.
        camera->position = carPosition - forward * 40;
        camera->rotation = carHeading;

        // A lap: crossing the start line (x 256 on the bottom straight) going right.
        frames_++;
        const bool right = carPosition.x >= 256;
        if (right && !wasRight_ && carPosition.y > 380)
        {
            if (lapStart_ > 0)
                best_ = best_ == 0 || frames_ - lapStart_ < best_ ? frames_ - lapStart_ : best_;
            lapStart_ = frames_;
            laps_++;
        }
        wasRight_ = right;
        if ((frames_ & 7) == 0)
            hud->format("lap %d   best %d.%02ds   %s", laps_, best_ / 60, best_ % 60 * 100 / 60,
                        boosting ? "BOOST" : onRoad(carPosition) ? "" : "grass!");

        // The echo smears everything while boosting (the main engine only: after a swap the
        // track may be on the sub engine, which can't capture).
        look->echo = tree()->engine() == Engine::Main && boosting ? 11 : 0;
    }

private:
    Vector2 velocity_;
    int lean_ = 0, frames_ = 0, lapStart_ = 0, best_ = 0, laps_ = 0;
    bool wasRight_ = false;
};
