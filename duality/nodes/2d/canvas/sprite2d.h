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

#include "duality/nodes/2d/canvas/node2d.h"
#include "duality/render/textures/texture.h"

#include <cstdint>

// Screens (platform/display_state.h), registered for scene files and the inspector.
DL_ENUM(Screens,
        DL_ENUM_VALUE(Screens, Top),
        DL_ENUM_VALUE(Screens, Bottom),
        DL_ENUM_VALUE(Screens, Both))

/// How a sprite reaches the screen. On a screen showing 3D, a sprite may be drawn by the 3D engine as a
/// textured square (a quad) instead of as a hardware sprite: any tint and alpha of its own, any number,
/// larger images. Elsewhere it is always a hardware sprite.
enum class DrawAs : uint8_t
{
    /// The engine decides: a quad on the 3D screen when a hardware sprite would need a workaround
    /// (tinted, its own alpha, larger than 64 pixels, rotated with all 32 rotations taken, past 128
    /// sprites, or behind another quad), else a hardware sprite.
    Auto = 0,
    /// Always a hardware sprite (tints take palette copies, alphas bitmap sprites).
    Sprite = 1,
    /// Always a quad on the 3D screen.
    Quad = 2,
};
DL_ENUM(DrawAs,
        DL_ENUM_VALUE(DrawAs, Auto),
        DL_ENUM_VALUE(DrawAs, Sprite),
        DL_ENUM_VALUE(DrawAs, Quad))

/// An image: a frame of a texture, centred on the node.
///
/// At most 128 sprites show per screen. Its texture's frames are uploaded to the sprite
/// memory of each screen in `screens` while the sprite is in the tree. A rotated or scaled sprite takes
/// one of 32 rotation matrices per screen. It shows only inside a box twice its size each way (its own
/// size near the bottom of a screen), so a long thin image turned far from level is cut off: draw it
/// across the middle of a square texture instead.
///
/// The node for characters, pickups and shots: anything small that moves. It is drawn as a hardware
/// sprite, an image the DS draws by itself from a table of 128 entries per screen (OAM, object
/// attribute memory), 8 to 64 pixels a side. Art larger than that is a `Background2D`; a sprite that plays animations is an
/// `AnimatedSprite2D`.
///
/// The scene file names the texture (its path under `art/` without the extension). Code picks the frame,
/// flips the image with a negative scale, or swaps the texture:
///
///     player->frame = 2;                                      // the texture's third frame
///     player->scale.x = -1;                                   // mirrored: facing left
///     player->setTexture(Texture::find("characters/robot"));
///
/// Video memory (VRAM) is paid per texture, the 128 entries per sprite. All of a texture's frames are in
/// VRAM together while a sprite uses it, so changing `frame` copies nothing, and a hundred sprites of one
/// texture hold its memory once. The texture is uploaded only to the screens in `screens()`: a sprite
/// that moves between the screens needs Both. Past 128 sprites on a 2D screen, the rest are not drawn.
///
/// On the screen showing 3D, `drawAs` lets the 3D engine draw the sprite as a textured square (a quad).
/// With Auto it does so when a hardware sprite would need a workaround: a tint, its own alpha, more than
/// 64 pixels, all 32 rotation matrices taken, more than 128 sprites, or behind another quad.
class Sprite2D : public Node2D
{
    DL_NODE(Sprite2D, Node2D)

public:
    /// Which of the texture's frames is shown (0: the first; out of range: the first).
    int frame = 0; // which of the texture's frames is shown (out of range: frame 0)
    /// Drawn as a window's shape instead of a picture: its opaque pixels are the screen's sprite window
    /// (a ScreenWindow with shape Sprites decides what shows there). A flashlight, a keyhole.
    bool asWindow = false;
    /// On the screen showing 3D: a hardware sprite or a quad drawn by the 3D engine (Auto: the engine
    /// decides). Quads share the 3D layer's place among the image layers.
    DrawAs drawAs = DrawAs::Auto;

    Sprite2D() = default;
    explicit Sprite2D(Texture *texture, Screens screens = Screens::Top)
        : texture_(texture), screens_(screens) {}
    ~Sprite2D() override { releaseTexture(); }

    /// The image: a texture by name (art/ files, by their path without the extension, or a texture made
    /// in code). A hardware sprite size (8 to 64 pixels a side), or an image imported for 3D (`"use":
    /// "both"` or `"3d"`), which shows only as a quad on the screen showing 3D.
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
