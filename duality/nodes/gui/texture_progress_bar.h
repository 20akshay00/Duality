// TextureProgressBar: a Range drawn as one texture whose frames are its fill levels (Godot's
// TextureProgressBar, with frames instead of a fill drawn at run time: the hardware draws a
// sprite whole). Decided 2026-11-28.
//
//     art/ui/health.png              the full bar, one image
//     art/ui/health.import.json      { "progressFrames": 17, "fill": "LeftToRight" }
//
//     { "name": "Health", "type": "TextureProgressBar", "parent": ".",
//       "props": { "position": [40, 12], "texture": "ui/health", "value": 75 } }
//
// The art converter cuts the image into the levels (frame 0 empty, the last full;
// duality/tools/art_import_settings.h), and the bar shows the frame nearest its value: with
// 17 levels, 75 of 0..100 shows frame 12. A texture with hand-drawn levels works the same.
// A frame or background behind or over the bar is a child Sprite2D. It doesn't take the
// focus or touches (a Range the player doesn't move).

#pragma once

#include "duality/nodes/2d/sprite_texture.h"
#include "duality/nodes/gui/range.h"

/// A bar showing its value as one of its texture's frames: frame 0 at minValue, the last at maxValue.
/// Make the frames from one image of the full bar with an import setting (progressFrames).
class TextureProgressBar : public Range
{
    DL_NODE(TextureProgressBar, Range)

public:
    /// The levels: a texture whose frames go from empty (0) to full (the last), by name (art/).
    Texture *texture() const { return image_.texture(); }
    void setTexture(Texture *texture);
    /// Which screens may show it. Its texture is uploaded to each.
    Screens screens() const { return image_.screens(); }
    void setScreens(Screens screens) { image_.setScreens(screens, isInsideTree(), name()); }
    /// On the screen showing 3D: a hardware sprite or a quad drawn by the 3D engine (Auto: the engine
    /// decides).
    DrawAs drawAs = DrawAs::Auto;

    // The frame for the value now (the nearest level). For the renderer.
    int shownFrame() const;

protected:
    void engineEnterTree() override;
    void engineExitTree() override;

private:
    SpriteTexture image_{Screens::Top};
};
