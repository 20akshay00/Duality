// Skim (scenes/skim.scene.json, the bottom screen; not in the hub: `run pc skim`, `build
// START_SCENE=skim`): a stone on a pond, moved by stylus gestures, which a full-screen Control passes
// on through its guiInput signal. Drag it, flick it to send it sliding, tap to drop it there, double
// tap to bring it back to the middle, long press to change its colour. The top line reports the last
// gesture with its numbers, to check the thresholds on the console (input.json's "gestures").

#pragma once

#include "look.h"

#include "duality/core/input/input.h"
#include "duality/nodes/2d/canvas/label.h"
#include "duality/nodes/2d/canvas/sprite2d.h"
#include "duality/nodes/object/node_ref.h"

inline void drawStone(Canvas &c, uint8_t body, uint8_t rim)
{
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16; x++)
            if (inDisc(x, y, 16, 16, 14))
                c.set(x, y, inDisc(x, y, 13, 13, 9) ? body : rim);
}
inline Texture stoneGreyTexture =
    Texture::procedural("stone_grey", 16, 16, [](Canvas &c) { drawStone(c, GREY, INK); });
inline Texture stoneGoldTexture =
    Texture::procedural("stone_gold", 16, 16, [](Canvas &c) { drawStone(c, GOLD, ORANGE); });

/// The pond: gestures move the stone; counts what it was given, for replays (--print Skimmer:taps).
class Skimmer : public Node2D
{
    DL_NODE(Skimmer, Node2D)

public:
    /// The stone.
    NodeRef<Sprite2D> stone;
    /// The line that reports the last gesture.
    NodeRef<Label> report;

    /// How many taps it was given (double taps included).
    int taps = 0;
    /// How many double taps.
    int doubleTaps = 0;
    /// How many long presses.
    int longPresses = 0;
    /// How many drags ended (flicks included).
    int drags = 0;
    /// How many flicks.
    int flicks = 0;

    void ready() override
    {
        setLook(rgb15(2, 6, 10));
        report->setText("drag, flick, tap, double tap, long press");
    }

    /// The pond's Control passes on what the stylus did.
    void onGesture(const input::Gestures &g)
    {
        if (g.tap)
            taps++;
        if (g.doubleTap)
        {
            doubleTaps++;
            stop({128, 96});
            report->format("double tap at %d %d", g.x, g.y);
        }
        else if (g.tap)
        {
            stop({fx12(g.x), fx12(g.y)});
            report->format("tap at %d %d", g.x, g.y);
        }
        if (g.longPress)
        {
            longPresses++;
            gold_ = !gold_;
            stone->setTexture(gold_ ? &stoneGoldTexture : &stoneGreyTexture);
            report->format("long press at %d %d", g.x, g.y);
        }
        if (g.dragging)
        {
            velocity_ = {};
            stone->position += Vector2{fx12(g.deltaX), fx12(g.deltaY)};
            report->format("drag %+d %+d", g.offsetX(), g.offsetY());
        }
        if (g.dragEnded)
            drags++;
        if (g.flick)
        {
            flicks++;
            velocity_ = g.flickVelocity / 60; // pixels per second -> per frame
            report->format("flick %d %d px/s", g.flickVelocity.x.roundToInt(), g.flickVelocity.y.roundToInt());
        }
    }

    void process() override
    {
        if (input::pressed("back"))
        {
            backToHub();
            return;
        }
        // Sliding: slows by 3 % a frame, bounces off the pond's edges.
        Vector2 &p = stone->position;
        p += velocity_;
        velocity_ = velocity_ * fx12::fromRaw(3973);
        if ((p.x < 8 && velocity_.x < 0) || (p.x > 248 && velocity_.x > 0))
            velocity_.x = -velocity_.x;
        if ((p.y < 24 && velocity_.y < 0) || (p.y > 184 && velocity_.y > 0))
            velocity_.y = -velocity_.y;
    }

private:
    Vector2 velocity_;
    bool gold_ = false;

    void stop(Vector2 at)
    {
        velocity_ = {};
        stone->position = at;
    }
};
