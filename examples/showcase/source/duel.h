// Duel (scenes/duel.scene.json, the top screen; not in the hub: `run pc duel`, `build START_SCENE=duel`):
// a battle written as coroutines (F13). Each turn reads top to bottom: the attacker lunges (a tween,
// awaited), the target blinks (another), the damage number rises, then the turn waits for A, or for
// the Beat timer on the slime's turn. No handler, flag or counter carries a turn from frame to frame.

#pragma once

#include "look.h"

#include "duality/core/input/input.h"
#include "duality/nodes/2d/canvas/sprite2d.h"
#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/object/coroutine.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/nodes/tree/timer.h"
#include "duality/nodes/tree/tween.h"

#include <cstdio>

/// A hero and a slime trade blows until the slime melts, one coroutine per turn.
class Duel : public Node2D
{
    DL_NODE(Duel, Node2D)

public:
    /// The hero's sprite.
    NodeRef<Sprite2D> hero;
    /// The slime's sprite.
    NodeRef<Sprite2D> slime;
    /// The line telling what happens.
    NodeRef<Label> message;
    /// The damage number that rises over the one hit.
    NodeRef<Label> damage;
    /// The pause after the slime's turn.
    NodeRef<Timer> beat;

    /// The slime's hit points (for replays: --print .:slimeHp).
    int slimeHp = 30;
    /// The hero's hit points.
    int heroHp = 20;
    /// Turns played, both sides counted.
    int turns = 0;

    void ready() override
    {
        setLook(rgb15(4, 3, 8));
        fight();
    }

    void process() override
    {
        if (input::pressed("back"))
            backToHub();
    }

private:
    Coroutine fight()
    {
        while (slimeHp > 0)
        {
            co_await heroTurn();
            if (slimeHp > 0)
                co_await slimeTurn();
        }
        message->setText("The slime melts away.");
        Tween &melt = createTween();
        melt.tweenProperty(*slime, "scale", Vector2{1.5_fx, 0.25_fx}, 30);
        co_await melt.finished;
        slime->visible = false;
    }

    Coroutine heroTurn()
    {
        message->setText("The hero attacks!");
        co_await lunge(*hero, 24);
        co_await blink(*slime);
        slimeHp -= 12;
        co_await rise(*slime, 12);
        say("The slime takes 12 damage.");
        co_await waitUntil([] { return input::pressed("battle_next"); });
        turns++;
    }

    Coroutine slimeTurn()
    {
        message->setText("The slime wobbles closer...");
        co_await waitSeconds(0.5_fx);
        co_await lunge(*slime, -24);
        co_await blink(*hero);
        heroHp -= 3;
        co_await rise(*hero, 3);
        beat->start();
        co_await beat->timeout; // a node's signal, set up in the scene file
        turns++;
    }

    // Steps out by `dx` pixels and back.
    Coroutine lunge(Sprite2D &who, int dx)
    {
        const Vector2 home = who.position;
        Tween &t = createTween();
        t.tweenProperty(who, "position", home + Vector2{fx12(dx), 0}, 6).setTrans(Trans::Quad);
        t.tweenProperty(who, "position", home, 10);
        co_await t.finished;
    }

    // Three quick blinks: the hit.
    Coroutine blink(Sprite2D &who)
    {
        Tween &t = createTween().setLoops(3);
        t.tweenProperty(who, "visible", false, 3);
        t.tweenProperty(who, "visible", true, 3);
        co_await t.finished;
    }

    // The damage number rises over `who` and fades out.
    Coroutine rise(Sprite2D &who, int amount)
    {
        char text[8];
        std::snprintf(text, sizeof text, "%d", amount);
        damage->setText(text);
        damage->position = who.position - Vector2{0, 20};
        damage->visible = true;
        Tween &t = createTween();
        t.tweenProperty(*damage, "position", damage->position - Vector2{0, 12}, 24).setEase(Ease::Out);
        co_await t.finished;
        damage->visible = false;
    }

    void say(const char *line)
    {
        char text[48];
        std::snprintf(text, sizeof text, "%s  (A)", line);
        message->setText(text);
    }
};
