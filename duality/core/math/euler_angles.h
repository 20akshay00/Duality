// A 3D rotation as three angles (Godot's Node3D.rotation), in binary radians (32768 = one turn).
//
// Applied in Godot's default order, YXZ: the basis is Ry(y) * Rx(x) * Rz(z), so a point is first
// rolled about z, then pitched about x, then turned about y (yaw). Each angle turns counter-clockwise
// when its axis points at the viewer (the right-hand rule).
//
// Ints, not fx12: binary radians wrap for free, like Node2D's rotation.

#pragma once

struct EulerAngles
{
    int x = 0; // pitch: positive tilts -z (forward) up towards +y
    int y = 0; // yaw: positive turns -z (forward) towards -x (left)
    int z = 0; // roll: positive turns +x (right) towards +y

    constexpr bool operator==(const EulerAngles &) const = default;
};
