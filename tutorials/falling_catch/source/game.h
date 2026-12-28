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
        if (over_)
            return;
        // Fill a place again a moment after it empties.
        for (int i = 0; i < Places; i++)
        {
            if (shelf_[i] == nullptr && --emptyFor_[i] <= 0)
                stock(i);
        }
        if (cat->idle())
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

    void stock(int place)
    {
        Random &rng = Random::game();
        int cacti = 0;
        for (const Falling *thing : shelf_)
            cacti += thing != nullptr && thing->bad;
        const bool cactus = cacti < 2 && rng.chance(1, 3);
        Falling *thing = (cactus ? cacti_ : crockery_).spawn(*things);
        thing->position = {40 + 44 * place, 139};
        if (!cactus)
            thing->sprite->frame = rng.range(0, 3); // cup, vase or clock
        shelf_[place] = thing;
    }

    /// Picks something near the cat for it to knock off. Everything gets faster as the score grows.
    void sendCat()
    {
        const int place = Random::game().range(0, Places);
        const int steps = place > lastPlace_ ? place - lastPlace_ : lastPlace_ - place;
        if (shelf_[place] == nullptr || steps > 2)
            return; // tries another next frame
        Falling &thing = *shelf_[place];
        const fx12 speed = 1.25_fx + fx12(score_) / 16;
        thing.speed = speed < 3 ? speed : 3_fx;
        const fx12 pace = 2_fx + fx12(score_) / 16;
        cat->speed = pace < 4 ? pace : 4_fx;
        cat->stareTime = score_ < 36 ? 30 - score_ / 2 : 12;
        cat->goFor(thing);
        shelf_[place] = nullptr; // the cat's now
        emptyFor_[place] = 150;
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
    Falling *shelf_[Places] = {}; // what stands where; nullptr once the cat has picked it
    int emptyFor_[Places] = {};   // frames until an empty place is filled
    int lastPlace_ = 2;
    int score_ = 0;
    bool over_ = false;
};
