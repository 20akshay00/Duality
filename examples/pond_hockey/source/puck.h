// Puck: slides over the ice, bounces off the walls and is struck by the paddles.

#pragma once

#include "paddle.h"

#include "duality/nodes/2d/physics/character_body2d.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/nodes/object/signal.h"

/// The puck. The walls stop it through the physics; the paddles are circles it checks itself, because a
/// paddle moves too, and gives the puck its speed.
class Puck : public CharacterBody2D
{
    DL_NODE(Puck, CharacterBody2D)

public:
    /// Player 0's paddle.
    NodeRef<Paddle> paddle0;
    /// Player 1's paddle.
    NodeRef<Paddle> paddle1;
    /// The most it moves in a frame, in pixels.
    /// @range 1 14 0.5
    fx12 topSpeed = 9;
    /// The part of its speed it keeps from one frame to the next.
    /// @range 0.9 1 0.001
    fx12 glide = 0.995;
    /// The part of its speed it keeps when it bounces off a wall.
    /// @range 0 1 0.05
    fx12 wallBounce = 0.9;
    /// The part of the speed between it and a paddle that it bounces back with.
    /// @range 0 1 0.05
    fx12 paddleBounce = 0.8;
    /// Whether it is in play: out of play it lies still, and nothing strikes it.
    bool inPlay = false;

    /// Emitted when it bounces off a wall, with how fast it met it, in pixels a frame.
    Signal<fx12> hitWall;
    /// Emitted when a paddle strikes it, with how fast the two met, in pixels a frame.
    Signal<fx12> struck;

    /// Puts it down at rest and in play.
    void place(Vector2 at)
    {
        position = at;
        velocity = {};
        inPlay = true;
    }

    void process() override
    {
        if (!inPlay)
            return;
        velocity = velocity * glide;
        slide();
        strike(*paddle0);
        strike(*paddle1);
        if (velocity.length() > topSpeed)
            velocity = velocity.normalized() * topSpeed;
    }

private:
    // This frame's way, with up to three walls on it (a corner is several).
    void slide()
    {
        Vector2 way = velocity;
        for (int bounces = 0; bounces < 3; bounces++)
        {
            const KinematicCollision2D wall = moveAndCollide(way);
            if (!wall || velocity.dot(wall.normal) >= 0)
                return;
            hitWall.emit(-velocity.dot(wall.normal));
            velocity = velocity.bounce(wall.normal) * wallBounce;
            way = wall.remainder.bounce(wall.normal);
        }
    }

    void strike(Paddle &paddle)
    {
        const fx12 reach = radius + paddle.radius;
        const Vector2 apart = position - paddle.position;
        const fx12 distance = apart.length();
        if (distance >= reach)
            return;
        // Exactly on top of each other there is no direction: towards the table's middle.
        const Vector2 away = distance > 0 ? apart.normalized() : Vector2{0, paddle.player == 0 ? -1 : 1};

        const fx12 closing = -(velocity - paddle.velocity).dot(away);
        if (closing > 0)
        {
            velocity = velocity + away * (closing * (paddleBounce + 1));
            struck.emit(closing);
        }
        // Out of the paddle; where a wall leaves no room for that, the paddle gives way.
        moveAndCollide(away * (reach - distance));
        const fx12 left = reach - (position - paddle.position).length();
        if (left > 0)
            paddle.moveAndCollide(away * -left);
    }
};
