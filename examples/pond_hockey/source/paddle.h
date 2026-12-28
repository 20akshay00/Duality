// Paddle: one player's paddle. It follows that player's stylus, or plays by itself while the player isn't
// there: in a game alone, or once the other player has left.

#pragma once

#include "table.h"

#include "duality/core/input/player_input.h"
#include "duality/core/random.h"
#include "duality/nodes/2d/physics/character_body2d.h"
#include "duality/nodes/object/node_ref.h"

#include <algorithm>

/// A player's paddle. It goes where the player's stylus is, at a limited speed, and keeps to their half.
class Paddle : public CharacterBody2D
{
    DL_NODE(Paddle, CharacterBody2D)

public:
    /// Whose it is: 0 has the goal at the bottom of the table, 1 the one at the top.
    /// @range 0 1
    int player = 0;
    /// The puck, which the computer watches.
    NodeRef<CharacterBody2D> puck;
    /// The most it moves in a frame, in pixels. With the puck's own top speed it must stay under the two
    /// radii together, or the paddle could jump over the puck.
    /// @range 1 12 0.5
    fx12 topSpeed = 8;
    /// The most the computer moves it in a frame, in pixels: how good the computer is.
    /// @range 1 12 0.25
    fx12 computerSpeed = 3;
    /// Where across the other goal the computer aims, in pixels from its middle. It picks a new place while
    /// the puck is in the other half.
    /// @range -34 34 1
    fx12 computerAim = 0;

    void ready() override { upDirection = {}; } // seen from above: every side is a wall

    void process() override
    {
        const input::Player &in = input::player(player);
        const bool computer = !in.isPresent();
        Vector2 target = position;
        if (computer)
            target = table::fromSideOf(player, computerTarget());
        else if (in.touch().held)
            target = table::fromSideOf(player, {fx12(in.touch().x), fx12(table::MIDDLE + in.touch().y)});

        // Its half ends at the middle line; the walls and the goal's mouth stop it elsewhere.
        const fx12 middle = table::MIDDLE;
        target.y = player == 0 ? std::max(target.y, middle + radius) : std::min(target.y, middle - radius);

        const Vector2 before = position;
        velocity = target - position;
        const fx12 most = computer ? computerSpeed : topSpeed;
        if (velocity.length() > most)
            velocity = velocity.normalized() * most;
        moveAndSlide();
        velocity = position - before; // what the puck is hit with
    }

private:
    // Where the computer wants to be, seen from its own side (its goal at the bottom).
    Vector2 computerTarget()
    {
        const Vector2 at = table::fromSideOf(player, position);
        const Vector2 ball = table::fromSideOf(player, puck->position);
        const fx12 speed = player == 0 ? puck->velocity.y : -puck->velocity.y; // above 0: towards its goal
        const bool inItsHalf = ball.y > table::MIDDLE;
        // Lying still where its paddle can touch it, a little over the middle line too: at the start of a
        // match the puck lies on the line.
        const bool toFetch = puck->velocity.length() < 1 && ball.y > table::MIDDLE - puck->radius / 2;
        // Strike that, or what is in front of it and not too fast.
        const fx12 centre = table::WIDTH / 2;
        if (toFetch || (inItsHalf && ball.y < at.y && speed < 3))
        {
            // From behind the puck, as seen from the place it aims at.
            const Vector2 goal = {centre + computerAim, table::GOAL_LINE};
            return ball + (ball - goal).normalized() * (puck->radius / 2);
        }
        // Random::game() gives the same numbers on both consoles.
        if (!inItsHalf)
            computerAim = Random::game().fx(-34, 34);
        // Otherwise stand between the puck and the goal, further back once the puck is in its half.
        return {centre + (ball.x - centre) * 0.45_fx, fx12(inItsHalf ? 342 : 318)};
    }
};
