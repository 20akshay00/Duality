// NinePatchRect: a panel drawn at any size from nine-patch art (render/textures/nine_patch.h):
// corners as drawn, edges and centre repeated. The dialogue boxes' and speech bubbles' frame
// (docs/dialogue-plan.md, D2b). The renderer draws it as one hardware sprite per piece.

#pragma once

#include "duality/nodes/2d/canvas/sprite_texture.h"
#include "duality/nodes/gui/control.h"

/// A panel drawn at any size from one image: its corners stay as drawn, and its edges and centre are
/// repeated to fill `size`. The frame of a dialogue box or a speech bubble.
///
/// The image's import settings give its four margins, the corners' widths and heights, as
/// `"ninePatch": [left, top, right, bottom]` in `NAME.import.json` beside it. Each margin is 8, 16 or
/// 32 pixels.
///
///     art/ui/box.png
///     art/ui/box.import.json     { "ninePatch": [16, 16, 16, 16] }
///
///     { "name": "Box", "type": "NinePatchRect", "parent": ".",
///       "props": { "position": [128, 352], "size": [240, 64], "texture": "ui/box" } }
///
/// `size` is the box, centred on the node, each side rounded down to a multiple of 8 and at least its
/// two margins. Scale and rotation don't apply; to grow a bubble, tween `size`.
///
/// It is drawn as hardware sprites, one per piece: a 240x64 box with 16-pixel margins takes 24 of the
/// 128 per screen. Plain edges, or patterns that repeat every 8 pixels, join without a seam at any
/// size; a longer pattern joins cleanly only where the box's length is a multiple of it. A see-through
/// box uses the screen's one sprite transparency level.
class NinePatchRect : public Control
{
    DL_NODE(NinePatchRect, Control)

public:
    /// The image, by name (art/): one imported with `"ninePatch"` margins in its import settings.
    Texture *texture() const { return image_.texture(); }
    void setTexture(Texture *texture);
    /// Which screens may show it. Its texture is uploaded to each.
    Screens screens() const { return image_.screens(); }
    void setScreens(Screens screens) { image_.setScreens(screens, isInsideTree(), name()); }

    // The box as drawn (nine_patch::drawnSide on each side); 0 x 0 without a nine-patch texture.
    int drawnWidth() const;
    int drawnHeight() const;

protected:
    void engineEnterTree() override;
    void engineExitTree() override;

private:
    SpriteTexture image_{Screens::Top};
};
