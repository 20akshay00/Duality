#pragma once

#include "cart.h"
#include "falling.h"
#include "high_score.h"

#include "duality/audio/audio.h"
#include "duality/core/random.h"
#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/nodes/tree/scene_pool.h"
#include "duality/nodes/tree/timer.h"
#include "duality/save/save.h"

/// The game: drops treasure and fireballs from the ledge and counts what the cart catches.
class Game : public Node2D
{
    DL_NODE(Game, Node2D)

public:
    /// The scene each piece of treasure is made from.
    const SceneData *treasureScene = nullptr;
    /// The scene each fireball is made from.
    const SceneData *fireballScene = nullptr;
    /// Where the falling things are added.
    NodeRef<Node2D> things;
    /// The cart, which bounces on a catch.
    NodeRef<Cart> cart;
    /// Shows the score.
    NodeRef<Label> scoreLabel;
    /// Shows the lives left.
    NodeRef<Label> livesLabel;
    /// Shows the best score so far.
    NodeRef<Label> bestLabel;
    /// Lives at the start; a caught fireball takes one.
    int lives = 3;

    void ready() override
    {
        save::load(highScore); // with no save yet, highScore keeps its defaults
        treasures_.init(*this, *treasureScene, 12);
        fireballs_.init(*this, *fireballScene, 6);
        showHud();
    }

    /// Connected to the timer's timeout: drops treasure, or one time in four a fireball.
    void dropSomething(Timer &)
    {
        if (over_)
            return;
        Random &rng = Random::game();
        const bool fireball = rng.chance(1, 4);
        ScenePool<Falling> &pool = fireball ? fireballs_ : treasures_;
        if (pool.active() == pool.capacity())
            return;
        Falling *thing = pool.spawn(*things);
        thing->position = {rng.range(16, 240), -16};
        // Faster as the score grows, up to 3 pixels a frame.
        const fx12 speed = rng.fx(1_fx, 1.5_fx) + fx12(score_) / 16;
        thing->speed = speed < 3 ? speed : 3_fx;
        if (!fireball)
            thing->sprite->frame = rng.range(0, 3); // coin, gem or crown
    }

    /// Connected to the cart's areaEntered: something reached the rim.
    void caught(Area2D &area)
    {
        Falling *thing = area.as<Falling>();
        if (thing == nullptr || thing->isQueuedForFree() || over_)
            return;
        thing->queueFree();
        if (thing->bad)
        {
            lives--;
            audio::play("hurt");
            if (lives == 0)
                endGame();
        }
        else
        {
            score_++;
            audio::play("catch");
            cart->bounce();
        }
        showHud();
    }

private:
    void showHud()
    {
        scoreLabel->format("Score %d", score_);
        livesLabel->format("Lives %d", lives);
        bestLabel->format("Best %d", highScore.best);
    }

    void endGame()
    {
        over_ = true;
        lastScore = score_;
        if (score_ > highScore.best)
        {
            highScore.best = score_;
            save::store(highScore);
        }
        tree()->changeScene("game_over", Transition::fade(30));
    }

    ScenePool<Falling> treasures_;
    ScenePool<Falling> fireballs_;
    int score_ = 0;
    bool over_ = false;
};
