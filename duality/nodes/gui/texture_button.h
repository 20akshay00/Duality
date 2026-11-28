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

#include "duality/nodes/2d/sprite2d.h"
#include "duality/nodes/gui/button.h"

/// A button drawn from one texture whose frames are its states: normal, pressed, focused, disabled.
class TextureButton : public Button
{
    DL_NODE(TextureButton, Button)

public:
    TextureButton() = default;
    ~TextureButton() override { releaseTexture(); }

    /// The image: one texture whose frames are the states, by name (art/). It must have a hardware
    /// sprite size (8 to 64 pixels a side).
    Texture *texture() const { return texture_; }
    void setTexture(Texture *texture);
    /// Which screens may show it (the stylus is on the bottom one). Its texture is uploaded to each.
    Screens screens() const { return screens_; }
    void setScreens(Screens screens);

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
    void acquireTexture();
    void releaseTexture();

    Texture *texture_ = nullptr;
    Screens screens_ = Screens::Bottom;
    bool acquired_ = false;     // holding references on texture_ for screens_
    bool stylusInside_ = false; // the stylus holds it, inside its box
};
