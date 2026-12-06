// A label that counts the frames its scene has run: it changes every frame, so a stutter in the
// 2D (which dual-screen 3D must not slow below 60 fps) shows as a jump in the count.

#pragma once

#include "duality/nodes/2d/canvas/label.h"

/// Shows how many frames have passed since the scene started.
class FrameCounter : public Label
{
    DL_NODE(FrameCounter, Label)

public:
    void process() override { format("2D frame %d", frames++); }

private:
    int frames = 0;
};
