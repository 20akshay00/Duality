// Sprite2D: a Node2D that is drawn.
//
// It describes WHAT to draw (a texture, on which screens, in what order); the
// renderer decides HOW (OAM slots, shared matrices, double size). Its position
// is the texture's centre.
//
// The texture is uploaded to VRAM on the allowed screens while the sprite is
// in the tree (see Texture's reference counting), so the texture and screens
// are set through functions that keep those counts right.

#pragma once

#include "duality/render/texture.h"
#include "duality/nodes/2d/node2d.h"

#include <cstdint>

// Which screens a sprite may appear on. It also decides which screens' VRAM
// its texture is uploaded to.
enum class Screens : uint8_t
{
    Top = 1,
    Bottom = 2,
    Both = 3,
};

DL_ENUM(Screens,
        DL_ENUM_VALUE(Screens, Top),
        DL_ENUM_VALUE(Screens, Bottom),
        DL_ENUM_VALUE(Screens, Both))

constexpr bool includes(Screens set, Screen screen)
{
    return (uint8_t(set) & (1u << int(screen))) != 0;
}

class Sprite2D : public Node2D
{
    DL_NODE(Sprite2D, Node2D)

public:
    int z = 0;     // draw order: higher is drawn on top; ties: later in the tree on top
    int frame = 0; // which of the texture's frames is shown (out of range: frame 0)

    Sprite2D() = default;
    explicit Sprite2D(Texture *texture, Screens screens = Screens::Top)
        : texture_(texture), screens_(screens) {}
    ~Sprite2D() override { releaseTexture(); }

    Texture *texture() const { return texture_; }
    void setTexture(Texture *texture);

    Screens screens() const { return screens_; }
    void setScreens(Screens screens);

protected:
    void engineEnterTree() override { acquireTexture(); }
    void engineExitTree() override { releaseTexture(); }

private:
    void acquireTexture();
    void releaseTexture();

    Texture *texture_ = nullptr;
    Screens screens_ = Screens::Top;
    bool acquired_ = false; // holding references on texture_ for screens_
};
