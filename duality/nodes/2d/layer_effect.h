// LayerEffect: a line effect on one background layer (docs/compositor.html, section 3): the
// child of the node that shows the layer (a Background2D, a TileMapLayer, or a Label, whose
// layer is the text of every Label on its screen). Once per frame, before the screen is drawn,
// the engine calls line() for each of the screen's 192 lines with that layer's settings on the
// line; an HBlank DMA then copies each line's registers into the hardware just before the
// line is drawn. Like a shader, but per line and per layer: it can't change things within a
// line, read pixels, or move sprites.
//
//     class Ripple : public LayerEffect        // a game's own, as a script
//     {
//         DL_NODE(Ripple, LayerEffect)
//     public:
//         void line(Engine, int y, LayerLine &l) const override
//         {
//             l.placement.refX += (sinFx(y * 1024 + phase) * 6).raw() >> 4; // fx12 -> 1/256 pixel
//         }
//         void process() override { phase = (phase + 400) & 0x7FFF; }
//         int phase = 0;
//     };
//
// What doesn't change from line to line (a sine of the node's rotation, a setting clamped) is
// worked out once a frame in beginLines(), which runs just before a screen's 192 line() calls:
// line() runs 192 times a frame per screen, so it should be a few operations.
//
// The settings arrive as the renderer placed the layer (a turned layer's reference point
// already advanced line by line); a layer's effects run in tree order, each on what the one
// before left. Hidden effects (visible off) don't run. An effect whose parent isn't on a
// screen's layer this frame (another took it) doesn't run there. Built in: WaveEffect,
// PerspectiveEffect. For the whole screen's settings: ScreenEffect; for the raw registers:
// RawLineEffect.

#pragma once

#include "duality/nodes/2d/node2d.h"
#include "duality/core/math/intrinsics.h" // DL_HOT
#include "duality/platform/display_state.h"

/// One line of the background layer a LayerEffect is attached to.
struct LayerLine
{
    /// Where the layer is on this line: screen pixel x shows the layer's pixel
    /// ((refX + pa * x) >> 8, (refY + pc * x) >> 8), in 1/256 pixels.
    ///
    /// The text layer (a Label's) only scrolls: refX and refY are its scroll (whole pixels count), and
    /// pa, pc are ignored.
    ImagePlacement placement;
    /// How opaque the layer is on this line: 0 (invisible) to 16 (opaque).
    ///
    /// The hardware has one level per line, the frontmost see-through layer's; a see-through layer turns
    /// the line's fade off.
    int opacity = 16;
};

/// A line effect on one background layer: changes where the layer is, and how opaque, line by line
/// (waves, perspective floors, fog). The child of the Background2D, TileMapLayer or Label it changes.
///
/// Make your own by deriving from it and overriding line(); WaveEffect and PerspectiveEffect are built in.
class LayerEffect : public Node2D
{
    DL_NODE(LayerEffect, Node2D)

public:
    /// Called once a frame for each screen where its parent shows the layer, just before that screen's
    /// line() calls: work out here what every line shares (a sine of the rotation, a clamped setting).
    virtual void beginLines(Engine engine) { (void)engine; }
    /// Called once per line `y` (0..191) of each screen where its parent shows the layer, before the
    /// frame is drawn: change `line` to move the layer or set its opacity on that line.
    ///
    /// It runs 192 times a frame per screen, so keep it to a few operations. It receives the layer as
    /// placed so far (by the renderer, then the effects before it in tree order).
    virtual void line(Engine engine, int y, LayerLine &line) const
    {
        (void)engine;
        (void)y;
        (void)line;
    }

    /// Return true if this effect places its image layer itself (a perspective floor, a spinning map).
    ///
    /// The parent's whole image is then loaded from its top-left corner (at most 512 x 512 pixels), at
    /// no offset, rotation or scale, instead of the part the screen sees; repeated to fill 512 x 512, and
    /// wrapping, if the parent's `repeat` is on.
    virtual bool placesLayer() const { return false; }
    /// Whether the parent (a Background2D or TileMapLayer) repeats its picture.
    bool parentRepeats() const;

protected:
    void engineEnterTree() override; // checks the parent
};
