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
// duality/asset_pipeline/art/art_import_settings.h), and the bar shows the frame nearest its value: with
// 17 levels, 75 of 0..100 shows frame 12. A texture with hand-drawn levels works the same.
// A frame or background behind or over the bar is a child Sprite2D. It doesn't take the
// focus or touches (a Range the player doesn't move).

#pragma once

#include "duality/nodes/2d/canvas/sprite_texture.h"
#include "duality/nodes/gui/range.h"

/// A bar showing its value as one of its texture's frames: frame 0 at minValue, the last at maxValue.
/// Make the frames from one image of the full bar with an import setting (progressFrames).
///
/// Use it for health, energy, timers and loading bars: a `Range` the player sees but doesn't move.
/// It takes no focus or touches; for a value the player sets, use `HSlider` or `VSlider`.
///
/// Draw the full bar as one image and put an import settings file beside it: the art converter cuts
/// the image into levels, frame 0 empty and the last full, filling LeftToRight, RightToLeft,
/// TopToBottom or BottomToTop. A texture with hand-drawn levels works the same. The bar shows the
/// frame nearest its value: with 17 levels, a value of 75 between 0 and 100 shows frame 12. A frame
/// or background around the bar is a child Sprite2D.
///
///     art/ui/health.png            the full bar
///     art/ui/health.import.json    { "progressFrames": 17, "fill": "LeftToRight" }
///
///     health->setValue(player.hp); // the bar shows the nearest level
///
/// It is drawn as a hardware sprite (a small image the DS draws over the backgrounds, 128 per
/// screen), so the texture must be a sprite size, 8 to 64 pixels a side. Its levels are uploaded to
/// VRAM once and shared by every bar using that texture (a 64x8 bar with 17 levels takes 4.3 KB), and a
/// change of value only changes the frame shown, with no drawing. `screens` defaults to the top
/// screen; on the screen showing 3D, `drawAs` chooses between a sprite and a quad drawn by the 3D
/// engine.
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
