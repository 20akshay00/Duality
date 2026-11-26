// CanvasLayer: its descendants are in screen space; no camera (camera2d.h) moves
// them. A HUD, menus: GUI controls belong in one on a screen with a camera, as
// touch is in screen pixels (docs/tilemaps.html, section 3).

#pragma once

#include "duality/nodes/object/node.h"

/// Its descendants are in screen space: no camera moves them (a HUD, menus).
///
/// Positions under it are screen pixels: the top screen is y 0 to 192, the bottom one 256 to 448. GUI
/// controls go under one on a screen with a camera, as touches are in screen pixels.
class CanvasLayer : public Node
{
    DL_NODE(CanvasLayer, Node)
};
