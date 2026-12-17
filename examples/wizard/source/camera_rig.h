// The play scene's camera rig (scenes/play.scene.json): it follows the wizard calmly (slower up and
// down, so jumps don't bob the picture) and turns only when L / R are held, speeding up and slowing
// smoothly; Y swings it round behind the wizard. The Camera3D is its child, behind and above. The wizard
// moves relative to the way this rig faces (source/wizard_player.h), so the rig never turns on its own:
// that would change what "left" means under the player's thumb. Y's swing aims at the way the wizard
// faced when Y was pressed, not where it faces now: the D-pad turns with the camera, so a moving aim
// would chase the wizard round as it turns to follow.

#pragma once

#include "duality/app.h"
#include "duality/core/input/input.h"
#include "duality/nodes/3d/node3d.h"
#include "duality/nodes/object/node_ref.h"

/// Follows `target` calmly and turns about it with L and R, carrying its camera child.
class CameraRig : public Node3D
{
    DL_NODE(CameraRig, Node3D)

public:
    /// What it follows.
    NodeRef<Node3D> target;
    /// The fastest it turns while L or R is held, in binary radians a frame (32768 = one turn; 220 is 2.4
    /// degrees).
    int turnSpeed = 220;
    /// How much of the way to its full turning speed (or to stopping) it gets each frame.
    /// @range 0.02 1 0.02
    fx12 turnEase = 0.15;
    /// How much of the way round behind the target it swings each frame after Y (1: at once).
    /// @range 0.02 1 0.02
    fx12 behindEase = 0.18;
    /// How much of the way to the target it closes each frame across the ground (1: at once).
    /// @range 0.02 1 0.02
    fx12 follow = 0.15;
    /// The same up and down: lower, so a jump moves the picture less.
    /// @range 0.02 1 0.02
    fx12 followHeight = 0.05;

    void ready() override
    {
        if (target)
            position = target->position;
    }

    void process() override
    {
        if (input::pressed("frame_times")) // Select: the DS's frame times on the bottom screen
            app::showFrameTimes(showingTimes = !showingTimes);
        const int wanted = (input::held("camera_left") ? turnSpeed : 0) - (input::held("camera_right") ? turnSpeed : 0);
        spin += (fx12(wanted) - spin) * turnEase;
        rotation.y = (rotation.y + spin.roundToInt()) & 0x7FFF;
        if (!target)
            return;
        swingBehind(wanted != 0);
        const Vector3 gap = target->position - position;
        position.x += gap.x * follow;
        position.z += gap.z * follow;
        position.y += gap.y * followHeight;
    }

private:
    fx12 spin = 0; // its turning speed now, binary radians a frame
    bool showingTimes = false;
    bool swinging = false;
    int swingTo = 0; // the yaw Y aims at, binary radians

    /// Y: the target's facing becomes the rig's, eased; L or R held takes over.
    void swingBehind(bool turning)
    {
        if (input::pressed("camera_behind"))
        {
            swinging = true;
            swingTo = target->rotation.y; // both face their -z: equal yaws, the camera behind
        }
        if (!swinging)
            return;
        const int gap = ((swingTo - rotation.y + 16384) & 0x7FFF) - 16384; // the short way round
        int step = (fx12(gap) * behindEase).roundToInt();
        if (step == 0)
            step = gap; // the last binary radian or two
        rotation.y = (rotation.y + step) & 0x7FFF;
        if (turning || rotation.y == (swingTo & 0x7FFF))
            swinging = false;
    }
};
