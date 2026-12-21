// Time and memory (course chapter 10, site/onboarding/budget.md): a ScenePool that fills up, work
// that grows with the number of nodes, and code timed with platform::ticks() on the console.
//
// A drops a ball and B pours one every frame. The balls come from a ScenePool of `capacity` slots
// taken from scene memory when the scene loads; a ball frees its slot (queueFree) when it reaches
// the bottom. Pouring keeps more balls falling than the pool holds, so it stops the game with the
// pool's message. X makes every ball do `BALL_DIVISIONS` fx12 divisions a frame, so the process
// stage grows with each ball until frames repeat. Once a second the node times 1000 fx12
// multiplications and 1000 fx12 divisions with platform::ticks().

#pragma once

#include "duality/app.h"
#include "duality/core/color.h"
#include "duality/core/input/input.h"
#include "duality/core/math/scalar/fixed.h"
#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/2d/canvas/sprite2d.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/nodes/servers/renderer.h"
#include "duality/nodes/tree/scene_pool.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/platform/os.h"
#include "duality/platform/platform.h" // ticks, ticksToMicros
#include "duality/render/textures/texture.h"

#include <cstdint>

inline constexpr uint16_t BUDGET_PALETTE[] = {rgb15(12, 24, 31)};

inline void drawBudgetDrop(Canvas &c) // a disc 8 pixels across
{
    for (int y = 0; y < 8; y++)
        for (int x = 0; x < 8; x++)
        {
            const int dx = 2 * x - 7, dy = 2 * y - 7;
            if (dx * dx + dy * dy <= 64)
                c.set(x, y, 1);
        }
}

inline Texture budgetDropTexture = Texture::procedural("drop", 8, 8, drawBudgetDrop);

inline bool heavyBalls = false;               // X: every ball works in process()
inline constexpr int BALL_DIVISIONS = 400;   // per ball per frame when heavy
inline volatile int32_t budgetSink = 0;       // so the compiler keeps the work

/// One falling ball, made by the Budget node's pool. It frees its slot at the bottom.
class Ball : public Node2D
{
    DL_NODE(Ball, Node2D)

public:
    void process() override
    {
        Vector2 p = position;
        p.y = p.y + 1;
        position = p;
        if (p.y > fx12(176))
            queueFree();

        if (heavyBalls)
        {
            // A chain of divisions the compiler can't skip (each needs the last).
            fx12 x = 3;
            for (int i = 0; i < BALL_DIVISIONS; i++)
                x = fx12(1000) / (x + fx12(1));
            budgetSink = x.raw();
        }
    }
};

/// A pool of balls that can be filled past its size, and the time and memory the scene uses.
class Budget : public Node2D
{
    DL_NODE(Budget, Node2D)

public:
    /// The ball's scene, instanced by the pool.
    const SceneData *ballScene = nullptr;
    /// Balls the pool holds. Its slots are taken from scene memory when the scene loads.
    int capacity = 24;

    /// Balls in use against the pool's size.
    NodeRef<Label> pool;
    /// Scene memory in use, and the pool's share of it.
    NodeRef<Label> memory;
    /// 1000 multiplications against 1000 divisions, timed on the console.
    NodeRef<Label> timing;
    /// The process stage of the last frame.
    NodeRef<Label> stage;
    /// Frames the screen has repeated.
    NodeRef<Label> repeated;

    void ready() override
    {
        render::setPalette(1, BUDGET_PALETTE, 1);
        render::setBackdrop(rgb15(4, 6, 12));
        pool_.init(*this, *ballScene, capacity);
    }

    void process() override
    {
        if (input::pressed("drop") || input::held("pour"))
            drop();
        if (input::pressed("heavy"))
            heavyBalls = !heavyBalls;

        if (app::frameCount() % 60 == 0)
            time();
        // Labels change a few times a second (a label is redrawn when its text changes).
        if (app::frameCount() % 15 == 0)
            show();
    }

private:
    void drop()
    {
        Ball *b = pool_.spawn(*this); // panics when every slot is in use
        drops_++;
        b->position = {fx12(16 + int(drops_ * 37 % 224)), fx12(120)};
    }

    // ARM9 cycles in `ticks` (67.03 a microsecond, 134.06 in DSi mode). On the PC host the time is
    // the PC's, so the cycles are what a DS would have had in that time.
    static uint32_t cycles(uint32_t ticks)
    {
        return uint32_t(uint64_t(platform::ticksToMicros(ticks)) * (os::isDSi() ? 134060 : 67030) / 1000);
    }

    void time()
    {
        fx12 x = 3;
        uint32_t t0 = platform::ticks();
        for (int i = 0; i < 1000; i++)
            x = x * fx12(0.999) + fx12(0.001);
        const uint32_t multiply = platform::ticks() - t0;
        t0 = platform::ticks();
        for (int i = 0; i < 1000; i++)
            x = fx12(1000) / (x + fx12(1));
        const uint32_t divide = platform::ticks() - t0;
        budgetSink = x.raw();
        multiplyCycles_ = cycles(multiply);
        divideCycles_ = cycles(divide);
    }

    void show()
    {
        const BumpAllocator &scene = tree()->sceneMemory();
        pool->format("Balls: %d of %d%s", pool_.active(), pool_.capacity(), heavyBalls ? " (heavy)" : "");
        memory->format("Scene memory %lu B, pool %lu B", (unsigned long)scene.used(),
                       (unsigned long)(pool_.slotBytes() * size_t(pool_.capacity())));
        timing->format("1000 x: %lu cycles, 1000 /: %lu", (unsigned long)multiplyCycles_,
                       (unsigned long)divideCycles_);
        const uint32_t budget = os::isDSi() ? 2240760 : 1120380;
        const uint32_t used = cycles(app::frameTimes()[FrameStage::Process]);
        stage->format("process(): %lu cycles (%lu %%)", (unsigned long)used,
                              (unsigned long)(uint64_t(used) * 100 / budget));
        repeated->format("Frames repeated: %lu", (unsigned long)app::droppedFrames());
    }

    ScenePool<Ball> pool_;
    uint32_t drops_ = 0;
    uint32_t multiplyCycles_ = 0, divideCycles_ = 0;
};
