// The bat: flies round a loop drawn as a Path2D (scenes/world.scene.json, "BatPath"), a PathFollow2D
// moved a little along the curve each frame.

#pragma once

#include "colours.h"

#include "duality/nodes/2d/paths/path_follow2d.h"
#include "duality/render/textures/texture.h"

inline void drawBat(Canvas &c) // a round body with two pointed wings, in 16x16
{
    for (int y = 5; y < 11; y++)
        for (int x = 6; x < 10; x++)
            c.set(x, y, BODY);
    for (int i = 0; i < 5; i++) // wings: rising to a point at each side
        for (int y = 6 - i / 2; y < 9; y++)
        {
            c.set(5 - i, y, BODY);
            c.set(10 + i, y, BODY);
        }
    c.set(7, 7, EYE);
    c.set(8, 7, EYE);
}

inline Texture batTexture = Texture::procedural("bat", 16, 16, drawBat);

/// A bat on a loop: moves `speed` pixels along its parent path every frame, round and round.
class Bat : public PathFollow2D
{
    DL_NODE(Bat, PathFollow2D)

public:
    /// How far it flies each frame, in pixels along the path.
    /// @range 0 8 0.25
    fx12 speed = 1;

    void process() override { progress += speed; }
};
