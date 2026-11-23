// Catcher: duality's first game (phase 4; design in docs/spawning-signals-collision.html).
//
// Fruit spawns at a random x above the top screen, falls through the gap onto
// the bottom screen, and frees itself when it has fallen off the bottom.
// Step 4a: spawning and freeing. Step 4b: a fruit that falls off the bottom
// emits `missed`; the game connects to it when spawning and counts misses.
// Step 4c: fruit and paddle are Area2Ds; a fruit touching the paddle emits
// `caught` (its areaEntered -> onTouch connection is in fruit.scene.json).
// Lives, game over and speed-up follow in 4d.
//
//   scenes/catcher.scene.json   the level: game (Catcher), a "fruits" container, the paddle
//   scenes/fruit.scene.json     one fruit: Fruit (an Area2D) + Sprite2D; instanced by a ScenePool
//
// World space: top screen y in [0, 192), gap, bottom screen y in [256, 448).
// Controls: the stylus or Left/Right move the paddle. A spawns as many fruit as
// there are free slots, at once, and shows how long each spawn took.

#include <cstdint>
#include <iterator> // std::size

#include "duality/app.h"
#include "duality/core/color.h"
#include "duality/core/debug.h"
#include "duality/core/input.h"
#include "duality/core/random.h"
#include "duality/platform/platform.h"
#include "duality/render/renderer.h"
#include "duality/render/texture.h"
#include "duality/scene/collision.h"
#include "duality/scene/node_ref.h"
#include "duality/scene/scene_pool.h"
#include "duality/scene/signal.h"
#include "duality/scene/sprite2d.h"

using input::Button;

constexpr int WORLD_BOTTOM = 448; // bottom edge of the bottom screen

// ---------------------------------------------------------------------------
// Palette and textures
// ---------------------------------------------------------------------------

enum Colour : uint8_t { CLEAR = 0, RED = 1, SHINE = 2, LEAF = 3, STEM = 4, WOOD = 5, WOOD_DARK = 6 };

const uint16_t PALETTE[] = {
    rgb15(27, 5, 6),   // RED
    rgb15(31, 22, 22), // SHINE
    rgb15(8, 24, 8),   // LEAF
    rgb15(14, 9, 4),   // STEM
    rgb15(26, 19, 10), // WOOD
    rgb15(17, 11, 5),  // WOOD_DARK
};

// An apple: a disc with a highlight, a stem and a leaf (16x16).
void drawFruit(Canvas &c)
{
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16; x++)
        {
            int dx = 2 * x - 15, dy = 2 * y - 19; // doubled distances from (7.5, 9.5)
            if (dx * dx + dy * dy <= 12 * 12)
                c.set(x, y, (x == 5 && (y == 6 || y == 7)) || (x == 6 && y == 6) ? SHINE : RED);
        }
    c.set(8, 2, STEM);
    c.set(8, 3, STEM);
    for (int x = 9; x < 12; x++)
        c.set(x, 2, LEAF);
    c.set(10, 1, LEAF);
}

// A wooden bar with darker ends (32x8).
void drawPaddle(Canvas &c)
{
    for (int y = 1; y < 7; y++)
        for (int x = 0; x < 32; x++)
            c.set(x, y, (x < 2 || x > 29 || y == 6) ? WOOD_DARK : WOOD);
}

Texture fruitTexture = Texture::procedural("fruit", 16, 16, drawFruit);
Texture paddleTexture = Texture::procedural("paddle", 32, 8, drawPaddle);

// ---------------------------------------------------------------------------
// Fruit: falls, and frees itself below the bottom screen
// ---------------------------------------------------------------------------

class Fruit : public Area2D
{
    DL_NODE(Fruit, Area2D)

public:
    fx12 speed = 1.5_fx; // pixels per frame
    Signal<Fruit &> missed; // fell off the bottom
    Signal<Fruit &> caught; // touched the paddle

    // Connected to this fruit's own areaEntered in fruit.scene.json. The mask
    // (1, the paddle's layer) means only the paddle is reported.
    void onTouch(Area2D &)
    {
        if (isQueuedForFree())
            return; // already caught or missed this frame
        caught.emit(*this);
        queueFree();
    }

    void process() override
    {
        position.y += speed;
        if (position.y > WORLD_BOTTOM + 16)
        {
            missed.emit(*this);
            queueFree(); // the pool's slot is free at the end of this frame; destroying
                         // the fruit then removes its connections
        }
    }
};

DL_TYPE(Fruit, DL_FIELD(speed), DL_SIGNAL(missed), DL_SIGNAL(caught), DL_METHOD(onTouch));

// ---------------------------------------------------------------------------
// Paddle: follows the stylus, or Left/Right
// ---------------------------------------------------------------------------

class Paddle : public Area2D
{
    DL_NODE(Paddle, Area2D)

public:
    fx12 speed = 3; // pixels per frame with the D-pad

    void process() override
    {
        const input::Touch &touch = input::touch();
        if (touch.held)
            position.x = touch.x;
        if (input::held(Button::Left))
            position.x -= speed;
        if (input::held(Button::Right))
            position.x += speed;
        fx12 half = halfSize.x;
        position.x = position.x < half ? half : position.x > 256 - half ? 256 - half : position.x;
    }
};

DL_TYPE(Paddle, DL_FIELD(speed));

// ---------------------------------------------------------------------------
// Catcher: the game (the scene's root)
// ---------------------------------------------------------------------------

class Catcher : public Node2D
{
    DL_NODE(Catcher, Node2D)

public:
    const SceneData *fruitScene = nullptr; // "fruitScene": "fruit"
    int maxFruits = 12;
    int spawnEvery = 40; // frames between spawns
    NodeRef<Node2D> fruits; // where fruit instances go

    void ready() override;
    void process() override;

    void onMissed(Fruit &fruit);
    void onCaught(Fruit &fruit);

private:
    Fruit *spawn();
    int missed_ = 0;
    int score_ = 0;

    ScenePool<Fruit> pool_;
    Random rng_;
    bool seeded_ = false;
    int timer_ = 0;
};

DL_TYPE(Catcher,
        DL_FIELD(fruitScene),
        DL_FIELD(maxFruits),
        DL_FIELD(spawnEvery),
        DL_FIELD(fruits),
        DL_METHOD(onMissed),
        DL_METHOD(onCaught));

void Catcher::ready()
{
    render::setPalette(1, PALETTE, int(std::size(PALETTE))); // entries 1.. (0 is transparent)
    render::setBackdrop(rgb15(4, 8, 14));
    pool_.init(*this, *fruitScene, maxFruits);

    debug::printAt(1, 1, "CATCHER (step 4c: collision)");
    debug::printAt(3, 1, "fruit       /");
    debug::printAt(4, 1, "slot          B");
    debug::printAt(5, 1, "scene mem     B");
    debug::printAt(6, 1, "cpu           %%");
    debug::printAt(7, 1, "missed        caught");
    debug::printAt(12, 1, "connections");
    debug::printAt(9, 1, "burst: spawn");
    debug::printAt(20, 1, "stylus or <>: move the paddle");
    debug::printAt(21, 1, "A: spawn into every free slot");
}

Fruit *Catcher::spawn()
{
    Fruit *f = pool_.spawn(*fruits);
    f->position = {rng_.range(16, 240), -16};
    f->speed = rng_.fx(0.75_fx, 2.5_fx);
    f->missed.connect<&Catcher::onMissed>(this); // from an instance to the level: made in code
    f->caught.connect<&Catcher::onCaught>(this);
    return f;
}

void Catcher::process()
{
    // Each game differs: seed from the frame count at the first button press.
    if (!seeded_ && (input::pressed(Button::A) || input::touch().pressed))
    {
        rng_.reseed(app::frameCount());
        seeded_ = true;
    }

    if (++timer_ >= spawnEvery && pool_.active() < pool_.capacity())
    {
        timer_ = 0;
        spawn();
    }

    // Burst: fill every free slot at once and time it.
    if (input::pressed(Button::A))
    {
        int count = pool_.capacity() - pool_.active();
        uint32_t t0 = platform::ticks();
        for (int i = 0; i < count; i++)
            spawn();
        uint32_t us = platform::ticksToMicros(platform::ticks() - t0);
        debug::printAt(9, 14, "%2d in %4lu us", count, (unsigned long)us);
        if (count > 0)
            debug::printAt(10, 14, "= %3lu us each", (unsigned long)(us / unsigned(count)));
    }

    debug::printAt(3, 10, "%2d", pool_.active());
    debug::printAt(3, 14, "%2d", pool_.capacity());
    debug::printAt(4, 10, "%4u", unsigned(pool_.slotBytes()));
    debug::printAt(5, 10, "%5u", unsigned(app::tree().sceneMemory().used()));
    debug::printAt(6, 10, "%3d", app::cpuPercent());
    debug::printAt(12, 13, "%3d", signals::connectionsUsed());
}

void Catcher::onMissed(Fruit &)
{
    missed_++;
    debug::printAt(7, 10, "%4d", missed_);
}

void Catcher::onCaught(Fruit &)
{
    score_++;
    debug::printAt(7, 22, "%4d", score_);
}
