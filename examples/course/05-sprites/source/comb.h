// The sprite comb (course chapter 5, site/onboarding/sprites.md): up to 144 sprites side by side on
// the same lines of the top screen. Each sprite is drawn whole by the hardware but shows only a
// 2-pixel bar at its left edge, and sprite i's bar is at x = 2i, so the bars make a comb whose
// teeth count the sprites. Where the comb stops early, the hardware ran out of time on those
// lines, or duality ran out of the 128 sprite table entries.
//
// Up / Down: 16 sprites more or fewer; Right / Left: one. A: the sprites' width (8, 16, 32 or 64
// pixels; a sprite costs line time by its width, not by what it shows). B: mirrored, which in
// duality takes a rotation setting (one, shared by all of them) and makes the hardware draw each
// sprite in a box twice as wide, at twice the cost per pixel.
//
// The bottom screen (source/comb_report.h) shows the counts.

#pragma once

#include "duality/core/color.h"
#include "duality/core/input/input.h"
#include "duality/nodes/2d/canvas/sprite2d.h"
#include "duality/nodes/servers/renderer.h"
#include "duality/render/textures/texture.h"

#include <cstdint>

// What the comb shows, for the report on the other screen.
struct CombState
{
    int count = 16;      // sprites on the line
    int width = 8;       // pixels
    bool mirrored = false;
};
inline CombState combState;

inline constexpr uint16_t COMB_PALETTE[] = {rgb15(31, 20, 8), rgb15(10, 26, 31)};

// A bar 2 pixels wide down the sprite's left edge, the rest transparent.
inline void drawBar(Canvas &c, uint8_t colour)
{
    for (int y = 0; y < c.height; y++)
    {
        c.set(0, y, colour);
        c.set(1, y, colour);
    }
}
inline void drawAmberBar(Canvas &c) { drawBar(c, 1); }
inline void drawBlueBar(Canvas &c) { drawBar(c, 2); }

// One texture per width and colour, each the smallest hardware size that is that wide.
inline Texture combBars[4][2] = {
    {Texture::procedural("bar8a", 8, 8, drawAmberBar), Texture::procedural("bar8b", 8, 8, drawBlueBar)},
    {Texture::procedural("bar16a", 16, 8, drawAmberBar), Texture::procedural("bar16b", 16, 8, drawBlueBar)},
    {Texture::procedural("bar32a", 32, 8, drawAmberBar), Texture::procedural("bar32b", 32, 8, drawBlueBar)},
    {Texture::procedural("bar64a", 64, 32, drawAmberBar), Texture::procedural("bar64b", 64, 32, drawBlueBar)},
};

/// A row of sprites on the same lines; each shows a 2-pixel bar, so the row counts what is drawn.
class Comb : public Node2D
{
    DL_NODE(Comb, Node2D)

public:
    static constexpr int MAX_TEETH = 144; // 16 past the hardware's 128
    static constexpr int TOP = 56;        // the first line the sprites cover

    void ready() override
    {
        render::setPalette(1, COMB_PALETTE, 2);
        render::setBackdrop(rgb15(3, 4, 8));
        // Added last to first: among sprites at the same zIndex the later one is in front and
        // goes first in the sprite table, so sprite 0 (the leftmost bar) is drawn first and the
        // ones that don't fit are at the right end.
        for (int i = MAX_TEETH - 1; i >= 0; i--)
            addChild(teeth_[i]);
        arrange();
    }

    void process() override
    {
        CombState &s = combState;
        const int before = s.count;
        if (input::pressed("more_16"))
            s.count += 16;
        if (input::pressed("fewer_16"))
            s.count -= 16;
        if (input::pressed("more_1"))
            s.count++;
        if (input::pressed("fewer_1"))
            s.count--;
        s.count = s.count < 0 ? 0 : s.count > MAX_TEETH ? MAX_TEETH : s.count;
        bool changed = s.count != before;
        if (input::pressed("next_width"))
        {
            s.width = s.width == 64 ? 8 : s.width * 2;
            changed = true;
        }
        if (input::pressed("mirror"))
        {
            s.mirrored = !s.mirrored;
            changed = true;
        }
        if (changed)
            arrange();
    }

private:
    static int widthIndex(int width) { return width == 8 ? 0 : width == 16 ? 1 : width == 32 ? 2 : 3; }

    void arrange()
    {
        const CombState &s = combState;
        Texture(&bars)[2] = combBars[widthIndex(s.width)];
        const int height = bars[0].height();
        for (int i = 0; i < MAX_TEETH; i++)
        {
            Sprite2D &tooth = teeth_[i];
            tooth.visible = i < s.count;
            tooth.setTexture(&bars[i & 1]);
            // The node is the sprite's centre; the bar is at its left edge, or its right edge
            // when mirrored. Either way it lands on x = 2i.
            const int centre = s.mirrored ? 2 * i - s.width / 2 + 2 : 2 * i + s.width / 2;
            tooth.position = Vector2{centre, TOP + height / 2};
            tooth.scale = Vector2{s.mirrored ? -1 : 1, 1};
        }
    }

    Sprite2D teeth_[MAX_TEETH];
};
