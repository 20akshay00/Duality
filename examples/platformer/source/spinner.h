// The spinner (scenes/spinner.scene.json): a bar that turns all the time near the level's end. Its
// shape is a rectangle that turns with it, so touching it is tested against the rotated outline.
// Also the plank texture of the ramp before it (a StaticBody2D tilted in world.scene.json).

#pragma once

#include "colours.h"
#include "walker.h"

#include "duality/nodes/2d/physics/area2d.h"
#include "duality/render/textures/texture.h"

// Both are drawn across the middle of a square texture: a turned sprite shows only inside a box twice
// its size, and a 32x8 one standing upright would be cut to its middle 16 rows.
inline void drawBlade(Canvas &c) // a 32x6 red bar with a dark rim, in 32x32
{
    for (int y = 13; y < 19; y++)
        for (int x = 0; x < 32; x++)
            c.set(x, y, y == 13 || y == 18 ? BLADE_DARK : BLADE);
}

inline void drawPlank(Canvas &c) // 32x8 of wood with dark edges, in 32x32; pieces join end to end
{
    for (int y = 12; y < 20; y++)
        for (int x = 0; x < 32; x++)
            c.set(x, y, y == 12 || y == 19 ? PLANK_DARK : PLANK);
}

inline Texture bladeTexture = Texture::procedural("blade", 32, 32, drawBlade);
inline Texture plankTexture = Texture::procedural("plank", 32, 32, drawPlank);

/// A bar that turns all the time; the walker touching it is sent back to `respawn`.
class Spinner : public Area2D
{
    DL_NODE(Spinner, Area2D)

public:
    /// How far it turns each frame, in 1/32768 of a turn (128: once round in about 4 seconds).
    /// @range -1024 1024 16
    int speed = 128;
    /// Where the walker goes when it touches the bar, in pixels, in the level's space.
    Vector2 respawn{816, 300};

    void process() override { rotation += speed; }

    /// Connected to bodyEntered: sends the walker back.
    void knockBack(PhysicsBody2D &body)
    {
        if (Walker *walker = body.as<Walker>())
        {
            walker->position = respawn;
            walker->velocity = {};
        }
    }
};
