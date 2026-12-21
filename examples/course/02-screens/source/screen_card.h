// Two screens (course chapter 2, site/onboarding/screens.md): what both scenes run. A ScreenCard
// shows which 2D engine draws its scene and which screen that engine drives now, and how long the
// scene has run; the panel's button swaps the two screens. A swap flips one hardware bit: each
// scene stays on its engine, keeps running, and is not loaded again, so the 3D (main engine only)
// moves to the other screen with the stage scene.

#pragma once

#include "duality/app.h"
#include "duality/core/color.h"
#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/nodes/servers/renderer.h"
#include "duality/render/textures/texture.h"

#include <cstdint>

inline constexpr uint16_t SCREENS_PALETTE[] = {rgb15(31, 31, 31)};

inline void drawScreensDot(Canvas &c) // a 4x4 square in the middle: marks the focused button
{
    for (int y = 2; y < 6; y++)
        for (int x = 2; x < 6; x++)
            c.set(x, y, 1);
}

inline Texture screensDotTexture = Texture::procedural("dot", 8, 8, drawScreensDot);

/// Names the engine that draws this scene and the screen it drives, and counts the seconds the
/// scene has run (a swap never loads it again).
class ScreenCard : public Node2D
{
    DL_NODE(ScreenCard, Node2D)

public:
    /// The engine and the screen.
    NodeRef<Label> where;
    /// The seconds since the scene loaded.
    NodeRef<Label> clock;

    void ready() override
    {
        render::setPalette(1, SCREENS_PALETTE, 1);
        render::setBackdrop(rgb15(4, 6, 12));
    }

    void process() override
    {
        const Screen screen = app::stage().screenOf(*tree());
        if (!shown_ || screen != shownScreen_)
        {
            shown_ = true;
            shownScreen_ = screen;
            where->format("%s engine, %s screen", tree()->engine() == Engine::Main ? "Main" : "Sub",
                          screen == Screen::Top ? "top" : "bottom");
        }
        if (frames_++ % 30 == 0) // a label is redrawn when its text changes: twice a second
            clock->format("running for %u s", unsigned(frames_ / 60));
    }

    /// The two screens trade scenes (the panel's Swap button).
    void onSwap() { app::stage().swapScreens(Transition::fade(12)); }

private:
    bool shown_ = false;
    Screen shownScreen_ = Screen::Top;
    uint32_t frames_ = 0;
};
