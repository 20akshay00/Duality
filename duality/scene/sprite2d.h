// Sprite2D: a Node2D that is drawn.
//
// It describes WHAT to draw; the renderer (step 1c) decides HOW (OAM slots,
// shared matrices, double size). The texture reference arrives with the
// texture registry in step 1c.

#pragma once

#include "duality/scene/node2d.h"

#include <cstdint>

// Which screens a sprite may appear on. Set once; it also decides which
// screens' VRAM its graphics are uploaded to.
enum class Screens : uint8_t
{
    Top = 1,
    Bottom = 2,
    Both = 3,
};

constexpr bool includes(Screens set, Screens screen)
{
    return (uint8_t(set) & uint8_t(screen)) != 0;
}

class Sprite2D : public Node2D
{
public:
    Screens screens = Screens::Top;
    int z = 0; // draw order: higher is drawn on top
    // (visible is inherited from Node2D)
};
