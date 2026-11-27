// Hud: a node type of the game (a script), derived from CanvasLayer.

#pragma once

#include "duality/nodes/2d/canvas_layer.h"

/// TODO: what a Hud is, in one sentence (the editor's tooltips show it).
class Hud : public CanvasLayer
{
    DL_NODE(Hud, CanvasLayer)

public:
    // A property the editor shows and scenes set: a field with a /// doc, listed in
    // DL_TYPE (hud.cpp) as DL_FIELD(speed).
    //     /// How fast it moves, in pixels per frame.
    //     fx12 speed = 2;

    void ready() override;   // once, the first time it enters the tree
    void process() override; // every frame
};
