// EchoEffect: the echo (display capture, docs/compositor.html section 4) as a node: while it
// is in the tree and visible, its screen shows each new picture blended with the last one,
// so moving things leave fading trails (motion blur, light streaks, ghosts).
//
//     { "name": "Trails", "type": "EchoEffect", "parent": ".", "props": { "strength": 12 } }
//
// Only the main engine can capture its picture: put it in a scene that draws with the main
// engine (a Dual scene, or a one-screen scene on the screen the main engine drives; swap
// the screens to echo the bottom one). While it is on, that engine's sprites must fit in
// 64 KB of VRAM. Code can do the same with screen::setEcho.

#pragma once

#include "duality/nodes/2d/node2d.h"

/// Moving things leave fading trails: each frame, the screen shows the new picture blended with the last
/// one (the DS's display capture). Motion blur, light streaks, ghosts.
///
/// Only on the screen the main engine drives; its sprites then have 64 KB of VRAM, not 128.
class EchoEffect : public Node2D
{
    DL_NODE(EchoEffect, Node2D)

public:
    /// How much of the last picture stays each frame, in sixteenths: 15 long trails, 4 a short blur.
    /// @range 1 15
    int strength = 10;

protected:
    void engineProcess() override;
    void engineExitTree() override;
};
