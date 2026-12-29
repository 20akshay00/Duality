// The look test's camera rig (scenes/look.scene.json): the D-pad turns it about the ruin, L and R move
// its camera (its first child) further and closer, Select shows the DS's frame times on the bottom screen.

#pragma once

#include "duality/app.h"
#include "duality/core/input/input.h"
#include "duality/nodes/3d/node3d.h"

/// Turns with the D-pad, carrying its camera round: left / right about the vertical axis, up / down
/// tilts (up to `maxTilt`). L and R move the camera along its view, between `nearest` and `furthest`.
class ViewRig : public Node3D
{
    DL_NODE(ViewRig, Node3D)

public:
    /// How far it turns each frame a direction is held, in binary radians (32768 = one turn; 192 is 2.1
    /// degrees).
    int turnSpeed = 192;
    /// The furthest it tilts up or down, in binary radians (6372 is 70 degrees).
    int maxTilt = 6372;
    /// The camera's nearest distance from the rig, in metres.
    fx12 nearest = fx12(2);
    /// The camera's furthest distance from the rig, in metres.
    fx12 furthest = fx12(12);

    void process() override
    {
        if (input::pressed("frame_times"))
            app::showFrameTimes(showingTimes = !showingTimes);
        const int yaw = (input::held("turn_left") ? turnSpeed : 0) - (input::held("turn_right") ? turnSpeed : 0);
        // Up raises the camera over the ruin: a negative pitch brings the back (+z, where the camera is) up.
        const int tilt = (input::held("turn_down") ? turnSpeed : 0) - (input::held("turn_up") ? turnSpeed : 0);
        rotation.y = (rotation.y + yaw) & 0x7FFF;
        int x = ((rotation.x + 16384) & 0x7FFF) - 16384; // signed, clamped, wrapped back
        x += tilt;
        x = x > maxTilt ? maxTilt : x < -maxTilt ? -maxTilt : x;
        rotation.x = x & 0x7FFF;

        Node3D *camera = firstChild3D();
        if (!camera)
            return;
        const fx12 step = fx12::fromRaw(205); // 5 cm a frame
        fx12 z = camera->position.z;
        if (input::held("closer"))
            z = z - step < nearest ? nearest : z - step;
        if (input::held("further"))
            z = z + step > furthest ? furthest : z + step;
        camera->position.z = z;
    }

private:
    bool showingTimes = false;

    Node3D *firstChild3D()
    {
        for (Node &child : children())
            if (auto *n = child.as<Node3D>())
                return n;
        return nullptr;
    }
};
