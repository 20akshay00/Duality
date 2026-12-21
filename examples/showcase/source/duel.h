// Duel (scenes/duel.scene.json, the top screen; not in the hub: `run pc duel`, `build START_SCENE=duel`):
// a battle written as coroutines (F13) that reports through a MessageLog (F16). Each turn reads top to
// bottom: it posts a line, the attacker lunges (a tween, awaited), the target blinks (another), the
// damage number rises, then the turn waits for the log to be done. The hero's turn runs the log in Wait
// mode (A moves each line on); the slime's in Auto mode (each line stays its time). No handler, flag or
// counter carries a turn from frame to frame.

#pragma once

#include "look.h"

#include "duality/core/input/input.h"
#include "duality/nodes/2d/canvas/sprite2d.h"
#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/2d/text/message_log.h"
#include "duality/nodes/object/coroutine.h"
#include "duality/nodes/object/node_ref.h"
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
    /// The lines telling what happens (the message log box's Log).
    NodeRef<MessageLog> log;
    /// The damage number that rises over the one hit.
    NodeRef<Label> damage;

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
        log->advance = MessageAdvance::Auto;
        log->post("DUEL_SLIME_MELTS");
        Tween &melt = createTween();
        melt.tweenProperty(*slime, "scale", Vector2{1.5_fx, 0.25_fx}, 30);
        co_await melt.finished;
        slime->visible = false;
    }

    Coroutine heroTurn()
    {
        log->advance = MessageAdvance::Wait; // A (battle_next, the log's nextAction) moves each line on
        log->post("DUEL_HERO_ATTACKS");      // a key: the log's Label shows it in the current language
        co_await log->idle;
        co_await lunge(*hero, 24);
        co_await blink(*slime);
        slimeHp -= 12;
        co_await rise(*slime, 12);
        log->postFormat(tr("DUEL_SLIME_HIT"), 12);
        co_await log->idle;
        turns++;
    }

    Coroutine slimeTurn()
    {
        log->advance = MessageAdvance::Auto; // each line stays lineSeconds (the scene file's)
        log->post("DUEL_SLIME_MOVES");
        co_await waitSeconds(0.5_fx);
        co_await lunge(*slime, -24);
        co_await blink(*hero);
        heroHp -= 3;
        co_await rise(*hero, 3);
        log->postFormat(tr("DUEL_HERO_HIT"), 3);
        co_await log->idle; // a node's signal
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
};
