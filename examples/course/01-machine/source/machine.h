// The machine (course chapter 1, site/onboarding/machine.md): how much of a frame's ARM9 time
// the game uses, and what happens past the end. Up and Down add or remove work, fx12
// multiplications in process(); the labels show the cycles the last frame used against the
// frame's budget and how many frames the screen has repeated. The ball moves 2 pixels a frame,
// so it slows down when frames repeat.

#pragma once

#include "duality/app.h"
#include "duality/core/color.h"
#include "duality/core/input/input.h"
#include "duality/core/math/scalar/fixed.h"
#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/2d/canvas/sprite2d.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/nodes/servers/renderer.h"
#include "duality/platform/os.h"
#include "duality/platform/platform.h" // ticksToMicros
#include "duality/render/textures/texture.h"

#include <cstdint>

inline constexpr uint16_t MACHINE_PALETTE[] = {rgb15(31, 20, 8)};

inline void drawMachineBall(Canvas &c) // a disc 8 pixels across
{
    for (int y = 0; y < 8; y++)
        for (int x = 0; x < 8; x++)
        {
            const int dx = 2 * x - 7, dy = 2 * y - 7;
            if (dx * dx + dy * dy <= 64)
                c.set(x, y, 1);
        }
}

inline Texture machineBallTexture = Texture::procedural("ball", 8, 8, drawMachineBall);

/// The frame budget made visible: work added with Up and Down, the cycles it costs, and the
/// frames the screen repeats when the work no longer fits.
class Machine : public Node2D
{
    DL_NODE(Machine, Node2D)

public:
    /// Multiplications added per press of Up.
    int step = 10000;

    /// The ball that crosses the screen at 2 pixels a frame.
    NodeRef<Sprite2D> ball;
    /// The console and its clock.
    NodeRef<Label> console;
    /// The work added.
    NodeRef<Label> work;
    /// The last frame's cycles against the budget.
    NodeRef<Label> cycles;
    /// Frames the screen has repeated.
    NodeRef<Label> repeated;

    void ready() override
    {
        render::setPalette(1, MACHINE_PALETTE, 1);
        render::setBackdrop(rgb15(4, 6, 12));
        console->setText(os::isDSi() ? "DSi mode: ARM9 at 134 MHz, 16 MB" : "DS mode: ARM9 at 67 MHz, 4 MB");
    }

    void process() override
    {
        if (input::pressed("more_work"))
            multiplications_ += step;
        if (input::pressed("less_work") && multiplications_ >= step)
            multiplications_ -= step;

        // The work: a chain of fx12 multiply-adds the compiler can't skip (each needs the last).
        fx12 x = 1;
        for (int i = 0; i < multiplications_; i++)
            x = x * fx12(0.999) + fx12(0.001);
        sink_ = x.raw();

        // The ball: 2 pixels a frame, however long the frame takes.
        Vector2 p = ball->position;
        p.x = p.x + 2;
        if (p.x > fx12(260))
            p.x = -4;
        ball->position = p;

        // Labels change a few times a second (a label is redrawn when its text changes).
        if (app::frameCount() % 15 == 0)
            show();
    }

private:
    void show()
    {
        // The frame's stages, in the platform's ticks, converted to microseconds and then to
        // ARM9 cycles: 67.03 a microsecond, 134.06 in DSi mode. (On the PC host the time is the
        // PC's, so the cycles are what a DS would have had in that time.)
        uint32_t ticks = 0;
        for (uint32_t t : app::frameTimes().ticks)
            ticks += t;
        const bool dsi = os::isDSi();
        const uint32_t used = uint32_t(uint64_t(platform::ticksToMicros(ticks)) * (dsi ? 134060 : 67030) / 1000);
        const uint32_t budget = dsi ? 2240760 : 1120380;
        work->format("Work: %d multiplications", multiplications_);
        cycles->format("%lu of %lu cycles (%lu %%)", (unsigned long)used, (unsigned long)budget,
                       (unsigned long)(uint64_t(used) * 100 / budget));
        repeated->format("Frames repeated: %lu", (unsigned long)app::droppedFrames());
    }

    int multiplications_ = 0;
    volatile int32_t sink_ = 0;
};
