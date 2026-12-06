// TextureButton: a Button that draws itself from one texture whose frames are its states
// (Godot's TextureButton, with frames instead of separate textures: one upload to VRAM, and
// a state change is only a frame number). Decided 2026-11-28.
//
//     { "name": "Play", "type": "TextureButton", "parent": ".",
//       "props": { "position": [128, 300], "texture": "ui/play_button" } }
//
//     art/ui/play_button.aseprite: frame 0 normal, 1 pressed, 2 focused, 3 disabled
//
// The frame shown: frameDisabled while disabled, else framePressed while the stylus holds it
// (inside its box) or A holds it while focused, else frameFocused while focused, else
// frameNormal. A frame the texture doesn't have shows frame 0, so a one-frame texture is a
// plain image button. With no size set, its box is the texture's size.

#pragma once

#include "duality/nodes/2d/canvas/sprite_texture.h"
#include "duality/nodes/gui/button.h"

/// A button drawn from one texture whose frames are its states: normal, pressed, focused, disabled.
///
/// Use it instead of `Button` when the button is a picture, such as an icon or a framed panel drawn
/// in the art program. It is pressed, focused and disabled as a `Button` is, and has the same
/// `pressed` signal; only its look comes from its own texture rather than from child nodes.
///
/// Draw the states as frames of one image: by default frame 0 normal, 1 pressed, 2 focused and 3
/// disabled (`frameNormal`, `framePressed`, `frameFocused`, `frameDisabled` change the order). A frame
/// the texture lacks shows frame 0, so a one-frame texture makes a plain image button. With no `size`
/// set, the box is the texture's size.
///
///     { "name": "Play", "type": "TextureButton", "parent": ".",
///       "props": { "position": [128, 300], "texture": "ui/play_button" } }
///
/// It is drawn as a hardware sprite (a small image the DS draws over the backgrounds, 128 per
/// screen), so the texture must be a sprite size: 8 to 64 pixels a side. It is uploaded once to the
/// VRAM of each screen in `screens` (by default the bottom one, where the stylus is), and a change of
/// state only changes the frame shown. On the screen showing 3D, `drawAs` chooses between a sprite and
/// a quad drawn by the 3D engine.
class TextureButton : public Button
{
    DL_NODE(TextureButton, Button)

public:
    /// The image: one texture whose frames are the states, by name (art/). It must have a hardware
    /// sprite size (8 to 64 pixels a side).
    Texture *texture() const { return image_.texture(); }
    void setTexture(Texture *texture);
    /// Which screens may show it (the stylus is on the bottom one). Its texture is uploaded to each.
    Screens screens() const { return image_.screens(); }
    void setScreens(Screens screens) { image_.setScreens(screens, isInsideTree(), name()); }
    /// On the screen showing 3D: a hardware sprite or a quad drawn by the 3D engine (Auto: the engine
    /// decides).
    DrawAs drawAs = DrawAs::Auto;

    /// The frame shown normally.
    /// @group Frames
    int frameNormal = 0;
    /// The frame shown while it is held down (by the stylus, or by A while focused).
    /// @group Frames
    int framePressed = 1;
    /// The frame shown while it has the focus.
    /// @group Frames
    int frameFocused = 2;
    /// The frame shown while disabled.
    /// @group Frames
    int frameDisabled = 3;

    // The frame to draw now, by its state (one the texture lacks: 0). For the renderer.
    int shownFrame() const;

protected:
    void engineEnterTree() override;
    void engineExitTree() override;
    void engineTouchPressed(Vector2 at) override { stylusInside_ = hasPoint(at); }
    void engineTouchHeld(Vector2 at) override { stylusInside_ = hasPoint(at); }
    void engineTouchReleased(Vector2 at, bool inside) override;

private:
    SpriteTexture image_{Screens::Bottom};
    bool stylusInside_ = false; // the stylus holds it, inside its box
};
