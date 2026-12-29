// The camera's pivot (scenes/cube.scene.json): the D-pad turns it, and the Camera3D, its child a
// few metres back, swings round the shapes with it. Start: the next scene (nextScene). Select:
// the DS's own frame times on the bottom screen, the 3D list's send among them (app::showFrameTimes).

#pragma once

#include "duality/app.h"
#include "duality/core/input/input.h"
#include "duality/nodes/3d/node3d.h"
#include "duality/nodes/tree/scene_tree.h"

/// Turns with the D-pad, carrying its children round: left / right about the vertical axis, up / down
/// tilts (up to `maxTilt`).
class Turntable : public Node3D
{
    DL_NODE(Turntable, Node3D)

public:
    /// How far it turns each frame a direction is held, in binary radians (32768 = one turn; 256 is 2.8
    /// degrees).
    int turnSpeed = 256;
    /// The furthest it tilts up or down, in binary radians (6372 is 70 degrees).
    int maxTilt = 6372;
    /// The scene Start goes to.
    const char *nextScene = "raw";

    void process() override
    {
        if (input::pressed("next_scene"))
            tree()->changeScene(nextScene);
        if (input::pressed("frame_times"))
            app::showFrameTimes(showingTimes = !showingTimes);
        const int yaw = (input::held("turn_left") ? turnSpeed : 0) - (input::held("turn_right") ? turnSpeed : 0);
        // Up raises the camera over the shapes: a negative pitch brings the back (+z, where the camera
        // is) up.
        const int tilt = (input::held("turn_down") ? turnSpeed : 0) - (input::held("turn_up") ? turnSpeed : 0);
        rotation.y = (rotation.y + yaw) & 0x7FFF;
        // Tilt as a signed angle (-16384 .. 16383), clamped, then wrapped back.
        int x = ((rotation.x + 16384) & 0x7FFF) - 16384;
        x += tilt;
        x = x > maxTilt ? maxTilt : x < -maxTilt ? -maxTilt : x;
        rotation.x = x & 0x7FFF;
    }

private:
    inline static bool showingTimes = false; // shared by the scenes' turntables
};
