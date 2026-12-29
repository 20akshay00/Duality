#pragma once

#include "falling.h"

#include "duality/nodes/2d/canvas/sprite2d.h"
#include "duality/nodes/tree/tween.h"

/// The cat on the shelf. Sent to something, it walks there, stares at you with a paw out, and pushes.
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

    /// Sends it to push something off the shelf.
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

        const fx12 goal = x - 26 * side_;
        const fx12 way = goal - position.x;
        scale.x = way < 0 ? -1 : 1; // the pictures face right
        const int frames = ((way < 0 ? -way : way) / speed).toInt() + 1;
        walking_ = true;
        createTween()
            .tweenProperty(*this, "position", Vector2{goal, position.y}, frames)
            .setTrans(Trans::Linear)
            .tweenCallback<&Cat::stare>(this)
            .tweenInterval(stareTime)
            .tweenCallback<&Cat::push>(this)
            .tweenInterval(14)
            .tweenCallback<&Cat::rest>(this);
    }

    void process() override
    {
        if (walking_)
            frame = ++steps_ / 6 % 2 == 0 ? StepA : StepB;
    }

private:
    enum Frame { StepA, StepB, Sit, PawOut, Push }; // the pictures in art/cat.png

    void stare()
    {
        walking_ = false;
        scale.x = side_;
        frame = PawOut;
    }

    void push()
    {
        frame = Push;
        target_->tip(side_);
    }

    void rest()
    {
        frame = Sit;
        target_ = nullptr;
    }

    Falling *target_ = nullptr;
    int side_ = 1; // which way it pushes: 1 for right, -1 for left
    int steps_ = 0;
    bool walking_ = false;
};
