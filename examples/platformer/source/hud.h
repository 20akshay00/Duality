// Hud: the platformer's HUD layer (a CanvasLayer, so it doesn't scroll).

#pragma once

#include "duality/nodes/2d/canvas/canvas_layer.h"

/// The HUD: the line of text over the level.
class Hud : public CanvasLayer
{
    DL_NODE(Hud, CanvasLayer)

public:
    void ready() override {}   // once, the first time it enters the tree
    void process() override {} // every frame
};
