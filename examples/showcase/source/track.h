// The track (art/track.png, made by make_art.py: keep the two shapes in step) and the car,
// shared by the drift scene (the top screen) and the radar (the bottom screen): two scenes,
// two scene trees, one car.

#pragma once

#include "duality/core/math/linalg/vector2.h"

#include <algorithm>

// The road: within 24 pixels of a rounded rectangle centred on (256, 256), half 190 x 160,
// corners of radius 100.
inline fx12 trackDistance(Vector2 p)
{
    const fx12 qx = (p.x - 256 < 0 ? 256 - p.x : p.x - 256) - (190 - 100);
    const fx12 qy = (p.y - 256 < 0 ? 256 - p.y : p.y - 256) - (160 - 100);
    const Vector2 outside{std::max(qx, fx12(0)), std::max(qy, fx12(0))};
    return outside.length() + std::min(std::max(qx, qy), fx12(0)) - 100;
}

inline bool onRoad(Vector2 p)
{
    const fx12 d = trackDistance(p);
    return d < 24 && d > -24;
}

// The car: where it is on the track (its pixels), which way it looks (binary radians, 0: up the
// image, 8192: right), how fast (pixels per frame).
inline Vector2 carPosition{220, 416};
inline int carHeading = 8192;
inline fx12 carSpeed = 0;
