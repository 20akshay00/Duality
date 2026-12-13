// Chase (scenes/chase.scene.json, the top screen): a top-down room of walls (maps/chase_map.tmj,
// written by make_chase_map.py) where three enemies find their way to the player around the walls
// with NavigationAgent2D. The d-pad moves the player; Start or Select goes back to the hub.

#pragma once

#include "look.h"

#include "duality/core/input/input.h"
#include "duality/nodes/2d/physics/character_body2d.h"

inline void drawChaseDisc(Canvas &c, Colour body) // a round creature, 16x16
{
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16; x++)
            if (inDisc(x, y, 16, 16, 11))
                c.set(x, y, body);
    c.set(6, 6, INK);
    c.set(9, 6, INK);
}
inline Texture chaseHeroTexture = Texture::procedural("chase_hero", 16, 16, [](Canvas &c) { drawChaseDisc(c, GOLD); });
inline Texture chaseEnemyTexture = Texture::procedural("chase_enemy", 16, 16, [](Canvas &c) { drawChaseDisc(c, RED); });

/// The chase scene's root: sets the look, and goes back to the hub on Start or Select.
class Chase : public Node2D
{
    DL_NODE(Chase, Node2D)

public:
    void ready() override { setLook(rgb15(2, 3, 2)); }
    void process() override
    {
        if (input::pressed("back"))
            backToHub();
    }
};

/// The chased player: walks in eight directions with the d-pad.
class ChaseHero : public CharacterBody2D
{
    DL_NODE(ChaseHero, CharacterBody2D)

public:
    /// Walking speed, in pixels per frame.
    fx12 walkSpeed = fx12::fromRaw(6144); // 1.5

    void process() override
    {
        velocity = Vector2{input::axis("move_left", "move_right"), input::axis("move_up", "move_down")} * walkSpeed;
        moveAndSlide();
    }
};
