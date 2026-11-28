// PerspectiveEffect: its parent's image layer as a floor seen in perspective, the "mode 7" of
// racing games and world maps (docs/compositor.html, section 3). A LayerEffect: the child of
// the Background2D or TileMapLayer that becomes the floor. The node is the camera standing on
// the image: its position (relative to its parent: in the image's pixels) is where, its
// rotation where it looks (0: up the image, towards smaller y). Below the horizon line each
// line shows one row of the floor, farther and wider the closer it is to the horizon; above
// it, the layer shows nothing.
//
//     { "name": "Floor", "type": "Background2D", "parent": ".", "props": { "texture": "track", "layer": "Back" } },
//     { "name": "Driver", "type": "PerspectiveEffect", "parent": "Floor",
//       "props": { "position": [256, 400], "horizon": 60, "height": 24, "fog": 12 } }
//
// The layer's image is loaded whole (at most 512 x 512 pixels; when the parent's `repeat` is
// on, repeated to fill 512 x 512 and wrapping forever: sizes that divide 512 tile seamlessly).
// Without repeat, beyond `drawDistance` the floor ends. With repeat, nothing hides the lines above
// the horizon: cover them (a sky on the front layer, or a ScreenWindow). With `fog`, the
// floor fades into what's behind it (the backdrop) with distance: its opacity line by line.

#pragma once

#include "duality/nodes/2d/layer_effect.h"

/// Its parent's image layer as a floor seen in perspective ("mode 7"): the node is a camera standing on the
/// image (position: where, in the image's pixels; rotation: which way it looks). Racing games, world maps.
class PerspectiveEffect : public LayerEffect
{
    DL_NODE(PerspectiveEffect, LayerEffect)

public:
    /// The screen line of the horizon: above it the layer shows nothing.
    /// @range 0 191
    int horizon = 64;
    /// How high the camera is above the floor, in the floor's pixels.
    /// @range 1 127
    int height = 32;
    /// The focal length, in screen pixels: larger looks through a narrower lens.
    /// @range 16 1024
    int focal = 160;
    /// How far the floor reaches before it ends, in its pixels (unless the parent repeats); with fog, the distance
    /// at which the fog is thickest.
    /// @range 16 4096
    int drawDistance = 1024;
    /// How far the floor fades into what's behind it (the backdrop) at drawDistance: 0 none, 16 gone.
    /// Nearer lines fade less.
    /// @range 0 16
    int fog = 0;

    void beginLines(Engine engine) override;
    DL_HOT void line(Engine engine, int y, LayerLine &line) const override;
    bool placesLayer() const override { return true; }

private:
    // What every line shares (beginLines).
    fx12 sin_, cos_;
    int height_ = 1, focal_ = 1, far_ = 16, fog_ = 0;
    bool repeats_ = false;
};
