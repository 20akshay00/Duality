#pragma once

#include "basket.h"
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

/// The game: drops fruit and rocks from the tree and counts what the basket catches.
class Game : public Node2D
{
    DL_NODE(Game, Node2D)

public:
    /// The scene each fruit is made from.
    const SceneData *fruitScene = nullptr;
    /// The scene each rock is made from.
    const SceneData *rockScene = nullptr;
    /// Where the falling things are added.
    NodeRef<Node2D> things;
    /// The basket, which bounces on a catch.
    NodeRef<Basket> basket;
    /// Shows the score.
    NodeRef<Label> scoreLabel;
    /// Shows the lives left.
    NodeRef<Label> livesLabel;
    /// Shows the best score so far.
    NodeRef<Label> bestLabel;
    /// Lives at the start; a caught rock takes one.
    int lives = 3;

    void ready() override
    {
        save::load(highScore); // with no save yet, highScore keeps its defaults
        fruits_.init(*this, *fruitScene, 12);
        rocks_.init(*this, *rockScene, 6);
        showHud();
    }

    /// Connected to the timer's timeout: drops a fruit, or one time in four a rock.
    void dropSomething(Timer &)
    {
        if (over_)
            return;
        Random &rng = Random::game();
        const bool rock = rng.chance(1, 4);
        ScenePool<Falling> &pool = rock ? rocks_ : fruits_;
        if (pool.active() == pool.capacity())
            return;
        Falling *thing = pool.spawn(*things);
        thing->position = {rng.range(16, 240), -8};
        // Faster as the score grows, up to 3 pixels a frame.
        const fx12 speed = rng.fx(1_fx, 1.5_fx) + fx12(score_) / 16;
        thing->speed = speed < 3 ? speed : 3_fx;
        if (!rock)
            thing->sprite->frame = rng.range(0, 3); // apple, pear or plum
    }

    /// Connected to the basket's areaEntered: something reached the rim.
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
            basket->bounce();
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

    ScenePool<Falling> fruits_;
    ScenePool<Falling> rocks_;
    int score_ = 0;
    bool over_ = false;
};
