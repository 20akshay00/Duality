// Chase (scenes/chase.scene.json, the top screen): a top-down room of walls (maps/chase_map.tmj,
// written by make_chase_map.py) where three enemies find their way to the player around the walls
// with NavigationAgent2D. Each guards a post: it chases the player who comes near, gives up when the
// player gets away and walks back, its states a StateMachine (F12a; `--print Enemy1:brain` shows the
// current one). The d-pad moves the player; Start or Select goes back to the hub.

#pragma once

#include "look.h"

#include "duality/core/input/input.h"
#include "duality/nodes/2d/navigation/navigation_agent2d.h"
#include "duality/nodes/2d/physics/character_body2d.h"
#include "duality/nodes/object/node_ref.h"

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

/// What a chase enemy is doing.
enum class EnemyState
{
    /// Standing at its post, dimmed, until the player comes within `sightRange`.
    Guard,
    /// Following the player, until the player is farther than `giveUpRange`.
    Chase,
    /// Walking back to its post, tinted orange; seeing the player on the way starts a chase again.
    Return,
};

/// An enemy guarding a post: chases the player who comes near, gives up when the player gets away,
/// and walks back.
class ChaseEnemy : public CharacterBody2D
{
    DL_NODE(ChaseEnemy, CharacterBody2D)

public:
    /// The player it watches.
    NodeRef<Node2D> hero;
    /// The path finder that walks it (a child NavigationAgent2D).
    NodeRef<NavigationAgent2D> agent;
    /// How near the player must come for it to give chase, in pixels.
    /// @range 0 256 1
    fx12 sightRange = 64;
    /// How far the player must get for it to give up, in pixels.
    /// @range 0 256 1
    fx12 giveUpRange = 112;
    /// What it is doing. The scene file picks the state it starts in.
    StateMachine<ChaseEnemy, EnemyState> brain;

    void ready() override { post_ = position; }
    void process() override { brain.process(*this); }

private:
    fx12 heroDistance() const { return (hero->globalPosition() - globalPosition()).length(); }

    // The states' methods: the build finds them by name, guardEnter for Guard's Enter and so on
    // (the editor's Docs, StateMachine page).
    void guardEnter()
    {
        agent->stop();
        modulate = Color::rgb(18, 18, 18);
    }
    void guardProcess()
    {
        if (heroDistance() < sightRange)
            brain.change(EnemyState::Chase);
    }

    void chaseEnter()
    {
        agent->targetNode = hero; // the agent follows the node wherever it goes
        modulate = Color::white();
    }
    void chaseProcess()
    {
        if (heroDistance() > giveUpRange)
            brain.change(EnemyState::Return);
    }

    void returnEnter()
    {
        agent->setTarget(post_);
        modulate = Color::rgb(31, 20, 8);
    }
    void returnProcess()
    {
        if (heroDistance() < sightRange)
            brain.change(EnemyState::Chase);
        else if (!agent->isMoving())
            brain.change(EnemyState::Guard); // at the post (or no way back: it guards where it is)
    }

    Vector2 post_;
};
