// The walker: the player, a CharacterBody2D (scenes/walker.scene.json).

#pragma once

#include "colours.h"
#include "particle_art.h"

#include "duality/core/input/input.h"
#include "duality/nodes/2d/particles/particles2d.h"
#include "duality/nodes/2d/physics/character_body2d.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/render/textures/texture.h"

#include <algorithm>

inline void drawPlayer(Canvas &c) // a 12x14 round character in 16x16
{
    for (int y = 2; y < 16; y++)
        for (int x = 2; x < 14; x++)
        {
            const int dx = 2 * x - 15, dy = 2 * y - 17;
            if (dx * dx + dy * dy <= 12 * 12 + 4)
                c.set(x, y, y >= 14 ? FEET : BODY);
        }
    c.set(9, 6, EYE);
    c.set(9, 7, EYE);
    c.set(12, 6, EYE);
    c.set(12, 7, EYE);
}

inline Texture playerTexture = Texture::procedural("player", 16, 16, drawPlayer);

/// The player: runs with left and right, jumps with A, B or up. Units are pixels and frames (1/60 s).
class Walker : public CharacterBody2D
{
    DL_NODE(Walker, CharacterBody2D)

public:
    /// Running speed, in pixels per frame.
    fx12 runSpeed = 2;
    /// How much the fall speed grows each frame, in pixels per frame (0.25).
    fx12 gravity = fx12::fromRaw(1024); // 0.25 px per frame, each frame
    /// The upward speed a jump starts with, in pixels per frame (up to 50 pixels high).
    fx12 jumpSpeed = 5;                 // up to 50 px high (v^2 / 2g)
    /// The fastest it falls, in pixels per frame.
    fx12 maxFallSpeed = 6;
    /// The dust kicked up at its feet while it runs on the floor.
    NodeRef<Particles2D> dust; // "Dust"

    void process() override
    {
        velocity.x = input::axis("left", "right") * runSpeed;
        // On the floor, only this frame's gravity (pressing onto it): speed gained
        // running up a slope doesn't carry the walker off its top.
        velocity.y = isOnFloor() ? gravity : std::min(velocity.y + gravity, maxFallSpeed);
        if (isOnFloor() && input::pressed("jump"))
            velocity.y = -jumpSpeed;
        if (velocity.y < 0 && !input::held("jump"))
            velocity.y = std::max(velocity.y, -jumpSpeed / 3); // let go early: a lower jump
        moveAndSlide();
        dust->emitting = isOnFloor() && velocity.x != 0; // turning off lets the puffs in the air finish
    }
};
