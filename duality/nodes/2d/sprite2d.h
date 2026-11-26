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
/// Which of the two screens something appears on. It also decides which screens' memory holds its
/// graphics, so Both costs VRAM on each.
enum class Screens : uint8_t
{
    /// The top screen only.
    Top = 1,
    /// The bottom (touch) screen only.
    Bottom = 2,
    /// Both screens: what is shown depends on where it is in the world.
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

/// An image: a frame of a texture, centred on the node.
///
/// Drawn by the hardware's sprites (128 per screen). Its texture's frames are uploaded to the sprite
/// memory of each screen in `screens` while the sprite is in the tree. A rotated or scaled sprite takes
/// one of 32 rotation matrices per screen.
class Sprite2D : public Node2D
{
    DL_NODE(Sprite2D, Node2D)

public:
    /// Which of the texture's frames is shown (0: the first; out of range: the first).
    int frame = 0; // which of the texture's frames is shown (out of range: frame 0)

    Sprite2D() = default;
    explicit Sprite2D(Texture *texture, Screens screens = Screens::Top)
        : texture_(texture), screens_(screens) {}
    ~Sprite2D() override { releaseTexture(); }

    /// The image: a texture by name (art/ files, by their path without the extension, or a texture made
    /// in code). It must have a hardware sprite size (8 to 64 pixels a side).
    Texture *texture() const { return texture_; }
    void setTexture(Texture *texture);

    /// Which screens may show the sprite. Its texture is uploaded to each of them.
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
