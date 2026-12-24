// WorldLabel2D: a Label that lives in the world: it scrolls with the camera and sorts among the sprites,
// because it is one (render/2d/sprite_text.h). The Renderer's collect() draws it: a WorldLabel2D never
// reaches the text layer, and its TileStrip only says whether the text changed.
#pragma once

#include "duality/nodes/2d/canvas/sprite2d.h" // Screens
#include "duality/nodes/2d/text/label.h"
#include "duality/render/2d/sprite_text.h"

/// Text in the world: damage numbers, name tags, signs. It scrolls with the `Camera2D` and is drawn among
/// the sprites by `zIndex`.
///
/// Everything a `Label` has, except where it is drawn. The position is the text's middle in height, and
/// `align` (`Center` unless set) says where the position is along it. The node's rotation and scale turn and
/// stretch the text, and `modulate` tints and fades it.
///
/// The text is drawn into a hardware sprite once, when it changes; moving it costs nothing more than moving
/// a sprite. It can be at most 64 by 32 pixels: about ten characters in one line, or two lines with a
/// `width`. The log says when a text is larger, and the rest isn't shown. For longer text use a `Label`, which
/// stays put on the screen.
///
///     { "name": "Damage", "type": "WorldLabel2D", "parent": "Slime",
///       "props": { "position": [0, -20], "text": "12", "color": "#ff6040", "zIndex": 10 } }
///
///     damage->format("%d", amount);
///     tree()->createTween().tweenProperty(*damage, "position", damage->position + Vector2{0, -16}, 30);
///
/// Cost: one of the 128 sprites a screen shows, 32 bytes to 1 KB of its sprite memory (256 bytes for
/// "128"), and as much of the RAM all of them share (Engine limits > World label memory). Each distinct pair of `color` and `outlineColor` takes one of the
/// screen's 16 sprite palettes of 16 colours, shared with the game's art. To change a colour every frame,
/// tween `modulate`.
class WorldLabel2D : public Label
{
    DL_NODE(WorldLabel2D, Label)

public:
    WorldLabel2D() { align = Align::Center; }

    /// Which screens may show the text. It takes sprite memory on each of them.
    Screens screens = Screens::Top;

    // The Renderer's, for a visible label: the picture, drawn first if the text changed; nullptr if there is
    // nothing to show.
    const Texture *updatePicture() const;
    // Where the picture's centre is from the node's position, before the node's rotation and scale.
    Vector2 pictureOffset() const { return {picture_.centreX(), picture_.centreY()}; }

protected:
    void engineExitTree() override;

private:
    mutable SpriteText picture_; // a cache of what is drawn, as Label::strip
};
