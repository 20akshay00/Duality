// The bottom screen's dial (course chapter 4): its pivot turns for ever, and Up and Down scale it.
// The dial is a Background2D on an image layer, so turning and scaling it changes four numbers of
// the layer's matrix a frame; no pixel is redrawn.

#pragma once

#include "duality/core/input/input.h"
#include "duality/nodes/2d/canvas/node2d.h"
#include "duality/nodes/tree/tween.h"

/// Turns about its own position, one turn every `turnFrames`; Up / Down: larger / smaller.
class Turner : public Node2D
{
    DL_NODE(Turner, Node2D)

public:
    /// How many frames one full turn takes (60 frames: a second).
    int turnFrames = 480;

    void ready() override
    {
        createTween().setLoops().tweenMethod<&Turner::setTurn>(this, 0, 32768, turnFrames);
    }

    void process() override
    {
        if (input::held("zoom_in") && zoom_ < 48)
            zoom_++;
        if (input::held("zoom_out") && zoom_ > 4)
            zoom_--;
        scale = Vector2{fx12::fromRaw(zoom_ << 8), fx12::fromRaw(zoom_ << 8)}; // zoom_ in 1/16
    }

    /// The angle, in binary radians (32768: a full turn).
    void setTurn(int turn) { rotation = turn & 0x7FFF; }

private:
    int zoom_ = 16; // 16: actual size
};
