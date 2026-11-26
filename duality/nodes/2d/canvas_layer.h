// CanvasLayer: its descendants are in screen space; no camera (camera2d.h) moves
// them. A HUD, menus: GUI controls belong in one on a screen with a camera, as
// touch is in screen pixels (docs/tilemaps.html, section 3).

#pragma once

#include "duality/nodes/object/node.h"

class CanvasLayer : public Node
{
    DL_NODE(CanvasLayer, Node)
};
