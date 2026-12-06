// CanvasLayer: its descendants are in screen space; no camera (camera2d.h) moves
// them. A HUD, menus: GUI controls belong in one on a screen with a camera, as
// touch is in screen pixels (docs/learning/tilemaps.html, section 3).

#pragma once

#include "duality/nodes/object/node.h"

/// Its descendants are in screen space: no camera moves them (a HUD, menus).
///
/// Positions under it are screen pixels: the top screen is y 0 to 192, the bottom one 256 to 448. GUI
/// controls go under one on a screen with a camera, as touches are in screen pixels.
///
/// Use it for whatever must stay put while a `Camera2D` scrolls the world: a score, a health bar, a
/// pause menu, the buttons on the touch screen. Without a camera nothing scrolls, so a game without one
/// behaves as if all its nodes were under a `CanvasLayer`. `Label`s never scroll, under one or not.
///
/// In the scene, it is a child of the root holding the HUD's nodes. It is a plain `Node`, with no position,
/// visibility or draw order of its own: to move, hide or fade the whole HUD, put one `Node2D` under it and
/// the HUD under that. A `Parallax2D` inside it doesn't scroll either.
///
/// It draws nothing itself and takes no hardware of its own. The sprites under it are ordinary hardware
/// sprites that count towards their screen's 128, and their order against the world's is still set by
/// `zIndex`.
class CanvasLayer : public Node
{
    DL_NODE(CanvasLayer, Node)
};
