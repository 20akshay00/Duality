# Giving the cat a job

Things fall off the shelf at random, so the top screen gives the player no reason to look at it. A cat changes that.
Crockery and cacti will stand on the shelf where you can see them, and the cat walks up to one, puts a paw out,
stares at you for half a second, and pushes. Whoever watches it knows what's coming next, and where.

## Waiting on the shelf

A thing now has to stand still until the cat pushes it. In `falling.h`, change `falling_` to start as `false`, and
add a second field below it:

```{code-block} cpp
:caption: source/falling.h, the fields at the end

    bool falling_ = false;
    int turn_ = 0; // how far it turns each frame; 32768 is a full turn
```

Add two functions above `process()`:

```{code-block} cpp
:caption: source/falling.h, above process()

    void ready() override
    {
        // Pops up on the shelf.
        sprite->scale = {0.5_fx, 0.5_fx};
        createTween().tweenProperty(*sprite, "scale", Vector2{1, 1}, 12).setTrans(Trans::Back).setEase(Ease::Out);
    }

    /// Starts the fall, turning the way it was pushed: 1 for right, -1 for left.
    void tip(int side)
    {
        falling_ = true;
        turn_ = side * 200;
    }
```

`ready()` runs for every instance a pool spawns, so each new thing pops up with the same spring as the mouse's
cushion. `tip` is for the cat to call. To make the thing turn as it falls, add this line in `process()`, after the one
that moves it:

```{code-block} cpp
:caption: source/falling.h, in process()

        sprite->rotation += turn_;
```

The pieces on the floor should lie level again, so `smash()` puts the rotation back:

```{code-block} cpp
:caption: source/falling.h, in smash()

        falling_ = false;
        sprite->rotation = 0;
```

## The cat

1. In `play`, add a Sprite2D under `Game` and name it `Cat`.
2. Set its `texture` to `cat` and its `position` to (128, 120), which puts its feet on the shelf.
3. In the Scene panel, drag `Cat` to just above `Things`. A node lower in the list is drawn in front, so the crockery
   will stand in front of the cat.
4. Attach a script, keep the class name `Cat`, and fill it in:

```{code-block} cpp
:caption: source/cat.h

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
```

`cat.png` has five frames, and the `enum` gives each one a name, so the script can say `frame = Push` where it would
otherwise say 4.

`goFor` is the whole job, written as one tween. Its steps run one after another:

- `tweenProperty` walks the cat to its place beside the thing. The number of frames is the distance divided by the
  speed, so a longer way takes longer. `Trans::Linear` keeps the pace even.
- `tweenCallback` calls one of the cat's own functions. `stare` puts the paw out, `push` tips the thing over, and
  `rest` sits down again.
- `tweenInterval` waits in between. The first wait is the warning, and `stareTime` sets how long the player gets.

The cat remembers which thing it's after in `target_`. `rest` clears it, and `idle()` tells the game that the cat is
ready for another. The pictures all face right, so a `scale.x` of -1 mirrors them when it turns left.

## Stocking the shelf

The timer has no work left. Delete `DropTimer` from the scene, and its connection goes with it.

In `game.h`, remove the `timer.h` include, add `#include "cat.h"`, and add a field after `things`:

```{code-block} cpp
:caption: source/game.h, after things

    /// The cat, which knocks things off the shelf.
    NodeRef<Cat> cat;
```

The shelf has five places, and the game keeps track of what stands in each. Add this at the start of the `private:`
part:

```{code-block} cpp
:caption: source/game.h, in private:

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
```

`stock` does what `dropSomething` did, except that the new thing goes to a place on the shelf and waits there.
Counting the cacti first means there's always something worth catching.

`sendCat` picks a place at random, but only within two of where the cat was last, so it never spends long on the way.
It also sets the pace. As the score grows, things fall faster, the cat walks faster, and the stare shrinks from 30
frames to 12.

The two need somewhere to remember the shelf. Put these beside `score_`:

```{code-block} cpp
:caption: source/game.h, beside score_

    Falling *shelf_[Places] = {}; // what stands in each place; nullptr once the cat is sent to it
    int lastPlace_ = 2;           // where the cat was sent last; it starts in the middle
```

Fill all five places at the start, in `ready()`, after the pools' `init` calls:

```{code-block} cpp
:caption: source/game.h, in ready()

        for (int i = 0; i < Places; i++)
            stock(i);
```

Then delete `dropSomething`, and write this in its place:

```{code-block} cpp
:caption: source/game.h, in place of dropSomething()

    void process() override
    {
        if (!cat->idle())
            return;
        // The cat has moved on from the place before last, so that one is filled again.
        for (int i = 0; i < Places; i++)
        {
            if (shelf_[i] == nullptr && i != lastPlace_)
                stock(i);
        }
        sendCat();
    }
```

The place the cat has just emptied stays empty until it has pushed something else, so nothing pops up under its paw.

Save the files, and set `Game`'s `cat` to `Cat` in the Inspector.

![The cat with a paw out towards a cup, staring at the player while a vase falls below](images/cat.png){.ds-screens}

Press F5 and look up now and then. The stare tells you where the next thing will fall, and the thing itself tells you
whether to be there. The lives still go below zero, so the last chapter ends the game when they run out.
