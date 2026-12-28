#pragma once

#include "falling.h"

#include "duality/nodes/2d/canvas/sprite2d.h"

/// The cat on the shelf. Given something to knock off, it walks there, stares at you with a paw out,
/// and pushes.
class Cat : public Sprite2D
{
    DL_NODE(Cat, Sprite2D)

public:
    /// How fast it walks, in pixels per frame.
    fx12 speed = 2;
    /// How long it stares before it pushes, in frames: the player's warning.
    int stareTime = 30;

    /// True when it has nothing to do.
    bool idle() const { return target_ == nullptr; }

    /// Sends it to knock something off the shelf.
    void goFor(Falling &thing)
    {
        target_ = &thing;
        // Stop on the near side of it, unless that is off the end of the shelf.
        const fx12 x = thing.position.x;
        side_ = position.x < x ? 1 : -1;
        if (x < 60)
            side_ = -1;
        if (x > 196)
            side_ = 1;
        time_ = 0;
    }

    void process() override
    {
        if (target_ == nullptr)
        {
            frame = Sit;
            return;
        }
        time_++;
        if (stage_ == Stage::Walk)
            walk();
        else if (stage_ == Stage::Stare && time_ >= stareTime)
        {
            frame = Push;
            target_->tip(side_);
            enter(Stage::Push);
        }
        else if (stage_ == Stage::Push && time_ >= 14)
        {
            target_ = nullptr;
            enter(Stage::Walk);
        }
    }

private:
    enum class Stage { Walk, Stare, Push };
    enum Frame { StepA, StepB, Sit, PawOut, Push }; // the pictures in art/cat.png

    void enter(Stage stage)
    {
        stage_ = stage;
        time_ = 0;
    }

    void walk()
    {
        const fx12 goal = target_->position.x - 26 * side_;
        const fx12 away = goal - position.x;
        if (away <= speed && away >= -speed)
        {
            position.x = goal;
            scale.x = side_;
            frame = PawOut;
            enter(Stage::Stare);
            return;
        }
        const int way = away > 0 ? 1 : -1;
        position.x += speed * way;
        scale.x = way;
        frame = time_ / 6 % 2 == 0 ? StepA : StepB;
    }

    Falling *target_ = nullptr;
    Stage stage_ = Stage::Walk;
    int side_ = 1; // which way it pushes: 1 right, -1 left
    int time_ = 0; // frames in this stage
};
