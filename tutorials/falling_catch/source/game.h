#pragma once

#include "cat.h"
#include "falling.h"
#include "high_score.h"
#include "mouse.h"

#include "duality/audio/audio.h"
#include "duality/core/random.h"
#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/nodes/tree/scene_pool.h"
#include "duality/save/save.h"

/// The game: keeps the cat's shelf stocked and counts what the mouse catches.
class Game : public Node2D
{
    DL_NODE(Game, Node2D)

public:
    /// The scene each piece of crockery is made from.
    const SceneData *crockeryScene = nullptr;
    /// The scene each cactus is made from.
    const SceneData *cactusScene = nullptr;
    /// Where the things on the shelf are added.
    NodeRef<Node2D> things;
    /// The cat, which knocks things off the shelf.
    NodeRef<Cat> cat;
    /// The mouse, which bounces on a catch.
    NodeRef<Mouse> mouse;
    /// Shows the score.
    NodeRef<Label> scoreLabel;
    /// Shows the lives left.
    NodeRef<Label> livesLabel;
    /// Shows the best score so far.
    NodeRef<Label> bestLabel;
    /// Lives at the start; a caught cactus takes one.
    int lives = 3;

    void ready() override
    {
        save::load(highScore); // with no save yet, highScore keeps its defaults
        crockery_.init(*this, *crockeryScene);
        cacti_.init(*this, *cactusScene);
        for (int i = 0; i < Places; i++)
            stock(i);
        showHud();
    }

    void process() override
    {
        if (over_ || !cat->idle())
            return;
        // The cat has moved on from the place before last, so that one is filled again.
        for (int i = 0; i < Places; i++)
        {
            if (shelf_[i] == nullptr && i != lastPlace_)
                stock(i);
        }
        sendCat();
    }

    /// Connected to the mouse's areaEntered: something landed on the cushion.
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
            mouse->bounce();
        }
        showHud();
    }

private:
    static constexpr int Places = 5; // on the shelf, 44 pixels apart

    /// Puts something new in an empty place, never more than two cacti at once.
    void stock(int place)
    {
        Random &rng = Random::game();
        int cacti = 0;
        for (const Falling *thing : shelf_)
        {
            if (thing != nullptr && thing->bad)
                cacti++;
        }
        const bool cactus = cacti < 2 && rng.chance(1, 3);
        ScenePool<Falling> &pool = cactus ? cacti_ : crockery_;
        Falling *thing = pool.spawn(*things);
        thing->position = {40 + 44 * place, 139};
        if (!cactus)
            thing->sprite->frame = rng.range(0, 3); // cup, vase or clock
        shelf_[place] = thing;
    }

    /// Picks something within two places of the cat. Everything gets faster as the score grows.
    void sendCat()
    {
        const int place = Random::game().range(0, Places);
        if (shelf_[place] == nullptr || place > lastPlace_ + 2 || place < lastPlace_ - 2)
            return; // picks again on the next frame
        Falling &thing = *shelf_[place];
        const fx12 speed = 1.25_fx + fx12(score_) / 16;
        thing.speed = speed < 3 ? speed : 3_fx;
        const fx12 pace = 2_fx + fx12(score_) / 16;
        cat->speed = pace < 4 ? pace : 4_fx;
        cat->stareTime = score_ < 36 ? 30 - score_ / 2 : 12;
        cat->goFor(thing);
        shelf_[place] = nullptr; // the cat's now
        lastPlace_ = place;
    }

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

    ScenePool<Falling> crockery_;
    ScenePool<Falling> cacti_;
    Falling *shelf_[Places] = {}; // what stands in each place; nullptr once the cat is sent to it
    int lastPlace_ = 2;           // where the cat was sent last; it starts in the middle
    int score_ = 0;
    bool over_ = false;
};
