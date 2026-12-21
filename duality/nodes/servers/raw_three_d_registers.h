// RawThreeDRegisters: the raw level beneath ScreenEnvironment's 3D group (docs/learning/3d.html, section 5i):
// the rendering engine's registers and SWAP_BUFFERS' switches as the hardware takes them, for what
// the environment has no property for yet (the rear plane bitmap, shadow volumes' manual sorting,
// edge colours per group of polygon IDs). A tree hands them out in process() (SceneTree::rawThreeD);
// asked for in a frame, they replace what the environment would set in that frame.
//
//     if (RawThreeDRegisters *raw = tree()->rawThreeD())
//     {
//         raw->registers.control |= gx_control::REAR_PLANE_BITMAP;
//         raw->swap.manualSort = true;
//     }
//
// They keep their values from frame to frame (set once, ask each frame); a new scene on the main
// engine starts them again from the hardware defaults.

#pragma once

#include "duality/platform/display_state.h" // ThreeDState
#include "duality/platform/three_d/gx_command.h"    // GxSwap

struct RawThreeDRegisters
{
    // Every register but `geometry` (the frame's list) and `priority` (the 2D renderer's).
    ThreeDState registers;
    // SWAP_BUFFERS: manual sorting is also turned on while sprites are drawn as quads.
    GxSwap swap;
};
