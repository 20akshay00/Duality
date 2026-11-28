// PerspectiveEffect: an image layer as a floor seen in perspective, the "mode 7" of
// racing games and world maps (docs/compositor.html, section 3). The node is the camera
// standing on the image: its position is where (in the image's pixels), its rotation where
// it looks (0: up the image, towards smaller y). Below the horizon line each line shows
// one row of the floor, farther and wider the closer it is to the horizon; above it, the
// layer shows nothing.
//
//     { "name": "Floor", "type": "Background2D", "parent": ".", "props": { "texture": "track", "layer": "Back" } },
//     { "name": "Driver", "type": "PerspectiveEffect", "parent": ".",
//       "props": { "layer": "Back", "position": [256, 400], "horizon": 60, "height": 24 } }
//
// The layer's image is loaded whole (at most 512 x 512 pixels; with `repeat`, repeated to
// fill 512 x 512 and wrapping forever: sizes that divide 512 tile seamlessly). Without
// repeat, beyond `drawDistance` the floor ends. With repeat, nothing hides the lines above
// the horizon: cover them (a sky on the front layer, or a ScreenWindow).

#pragma once

#include "duality/nodes/2d/background2d.h" // ImageLayer
#include "duality/nodes/2d/line_effect.h"

/// An image layer as a floor seen in perspective ("mode 7"): the node is a camera standing on the image
/// (position: where, rotation: which way it looks). Racing games, world maps, flying.
class PerspectiveEffect : public LineEffect
{
    DL_NODE(PerspectiveEffect, LineEffect)

public:
    /// The image layer that becomes the floor (its Background2D or TileMapLayer at the screen's origin).
    ImageLayer layer = ImageLayer::Back;
    /// The screen line of the horizon: above it the layer shows nothing.
    /// @range 0 191
    int horizon = 64;
    /// How high the camera is above the floor, in the floor's pixels.
    /// @range 1 127
    int height = 32;
    /// The focal length, in screen pixels: larger looks through a narrower lens.
    /// @range 16 1024
    int focal = 160;
    /// How far the floor reaches before it ends, in its pixels (without repeat).
    /// @range 16 4096
    int drawDistance = 1024;
    /// Whether the image repeats forever (the layer's map filled with it, wrapping).
    bool repeat = false;

    void line(Engine engine, int y, LineState &state) const override;
    uint8_t ownedLayers() const override { return uint8_t(1u << int(layer)); }
    bool tilesLayers() const override { return repeat; }
};
