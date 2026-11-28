// Background2D: a large image on one of the screens' image layers (BG2, BG3),
// behind all sprites (docs/art.html, section 8).
//
//     { "name": "Sky", "type": "Background2D",
//       "props": { "texture": "scenes/sky", "layer": "Back", "screens": "Both" } }
//
// Its texture is art larger than 64x64 (a background texture, texture.h): any
// size, as long as its distinct 8x8 tiles fit in the screen's tile pool (1023
// tiles, shared by both layers). Its position is the image's TOP-LEFT corner in
// world coordinates (Sprite2D's is the centre), so (0, 0) fills the top screen
// from its corner; moving the node scrolls the image, clipped at the screen edges.
//
//   layer    the name of an Image layer in the screen's plan (platform/screen_plan.h): Front
//            (BG2) or Back (BG3, behind Front) in the standard plan.
//   screens  which screens may show it, and whose VRAM holds its tiles.
//
// Rotation and scale turn and scale the image about its top-left corner (the layers are
// extended rotation backgrounds; to turn about the middle, offset it under a parent). The
// layer's map holds 64x64 cells, so far zoomed out, an image is clipped at 512x512 pixels.
// What a layer can't do, unlike a sprite:
//   - a layer shows one image per screen: if two on the same layer overlap a
//     screen, the later one in the tree is shown (RenderStats::hiddenBackgrounds).

#pragma once

#include "duality/render/texture.h"
#include "duality/nodes/2d/node2d.h"
#include "duality/nodes/2d/sprite2d.h" // Screens

DL_ENUM(ImageLayer,
        DL_ENUM_VALUE(ImageLayer, Front),
        DL_ENUM_VALUE(ImageLayer, Back))

/// A large image (art larger than 64x64) on one of a screen's image layers, its top-left corner at the
/// node.
///
/// Rotation and scale turn and scale the image about that corner. A layer shows one image per screen: if
/// two on the same layer overlap a screen, the later one in the tree is shown.
class Background2D : public Node2D
{
    DL_NODE(Background2D, Node2D)

public:
    /// Which layer shows it: a layer's name in the screen plan (the standard plan's: Front, in front of
    /// Back). On a screen whose plan has no such layer it isn't shown.
    /// @screenLayer
    const char *layer = "Front";
    /// Whether the picture repeats beyond its edges (Godot's texture_repeat): what a line effect shifts or
    /// tilts in from outside (a WaveEffect's edges, a PerspectiveEffect's distance) is more of the picture,
    /// not nothing. Sizes that divide 512 repeat seamlessly. (Only with such an effect: a plain layer shows
    /// one copy.)
    bool repeat = false;

    Background2D() = default;
    ~Background2D() override { releaseTexture(); }

    /// The image: a background texture (art larger than 64x64), by name. Its distinct 8x8 tiles must
    /// fit in the screen's image tile pool (1023 tiles, shared by both layers).
    Texture *texture() const { return texture_; }
    void setTexture(Texture *texture); // must be a background texture (panics otherwise)

    /// Which screens may show it. Its tiles are uploaded to each of them.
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
