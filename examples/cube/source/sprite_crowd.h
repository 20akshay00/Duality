// 64 robots in an 8 x 8 grid (scenes/sprites.scene.json), to measure what Sprite3Ds cost the DS: A shows
// or hides them, Select (the Turntable's) shows the frame times. Opaque, so they are drawn in one run.

#pragma once

#include "duality/core/input/input.h"
#include "duality/nodes/3d/sprites/animated_sprite3d.h"

/// 64 walking robots on a grid, `spacing` metres apart, hidden until A is pressed.
class SpriteCrowd : public Node3D
{
    DL_NODE(SpriteCrowd, Node3D)

public:
    static constexpr int SIDE = 8;

    /// Metres between neighbours.
    fx12 spacing = fx12(3) / 2;
    /// Metres per texel of each robot.
    fx12 pixelSize = fx12(3) / 64;

    void ready() override
    {
        visible = false;
        for (int i = 0; i < SIDE * SIDE; i++)
        {
            AnimatedSprite3D &robot = robots_[i];
            robot.setTexture(Texture::find("characters/robot_anim"));
            robot.setAnimation("Walk");
            robot.pixelSize = pixelSize;
            robot.position = {spacing * (i % SIDE) - spacing * (SIDE - 1) / 2, 0,
                              spacing * (i / SIDE) - spacing * (SIDE - 1) / 2};
            robot.speed = fx12(1) + fx12::fromRaw((i * 397) & 2047); // out of step with each other
            addChild(robot);
        }
    }

    void process() override
    {
        if (input::pressed("switch_animation"))
            visible = !visible;
    }

private:
    AnimatedSprite3D robots_[SIDE * SIDE];
};
