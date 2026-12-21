// RearPlane3D: the rear plane bitmap as a node (docs/learning/3d.html, section 5i). The 3D renderer
// (nodes/servers/renderer_3d.cpp) finds it, turns gx_control::REAR_PLANE_BITMAP on, sets the scroll and calls
// write(), which fills texture slots 2 and 3 (textures_3d::reserveRearPlane) only when something they
// are made from changed: the textures, `depth`, the camera's near and far, the depth mode or fog. A
// rewrite is 256 KB of video memory, so it must not happen every frame.
//
// Depth: each grey level 0..255 of the depth map is a distance from zNear (black) to zFar (white),
// linear in metres; a 256-entry table turns them into the hardware's 15-bit depths
// (fog_table::depthAt), so no pixel needs a division.

#pragma once

#include "duality/core/math/scalar/fixed.h"
#include "duality/nodes/object/node.h"
#include "duality/render/3d/fog_table.h"
#include "duality/render/textures/textures_3d.h"

#include <cstdint>

class Texture;

/// A picture behind everything 3D, with a depth per pixel: 3D things can pass in front of or behind
/// parts of it.
///
/// `texture` is the picture: an image with import settings `{ "use": "3d", "format3d": "Direct" }`,
/// up to 256 x 256 pixels. A smaller one repeats; a pixel is either opaque or see-through (the 2D
/// layers behind the 3D show there). `depthMap`, a greyscale image with import settings
/// `{ "depthMap": true }`, gives each pixel's distance from the camera: black is the camera's `zNear`,
/// white its `zFar`, linear in metres between. Without one the whole picture is `depth` metres away.
///
/// The project's VRAM recipe must be "3DAllVram": the picture and its depths take two of the four
/// texture banks, which leaves 3D textures 256 KB. Changing the textures, `depth`, the camera's
/// `zNear` or `zFar`, or the environment's depth mode or fog rewrites 256 KB of video memory: fine
/// once, not every frame. Scrolling costs nothing.
///
///     { "name": "Backdrop", "type": "RearPlane3D",
///       "props": { "texture": "castle", "depthMap": "castle_depth" } }
///
/// One per screen: the 3D on the top screen shows the last RearPlane3D in the scene.
class RearPlane3D : public Node
{
    DL_NODE(RearPlane3D, Node)

public:
    /// The picture: a 3D texture in the Direct format, at most 256 x 256 pixels (a smaller one repeats).
    Texture *texture = nullptr;
    /// Each pixel's distance from the camera, as grey: black at zNear, white at zFar. A 3D texture made with
    /// the import setting "depthMap"; none: `depth` everywhere.
    Texture *depthMap = nullptr;
    /// The picture's distance from the camera in metres when there is no depth map. Past the camera's
    /// zFar it is behind everything.
    /// @range 0 4096
    fx12 depth = 1000;
    /// Moves the picture left by this many pixels; it wraps round every 256.
    /// @range 0 255
    int scrollX = 0;
    /// Moves the picture up by this many pixels; it wraps round every 256.
    /// @range 0 255
    int scrollY = 0;

    // CLRIMAGE_OFFSET from the scroll.
    uint16_t hardwareOffset() const { return uint16_t((scrollX & 255) | (scrollY & 255) << 8); }
    // Writes the bitmaps if what they are made from changed since the last write (or the VRAM recipe
    // changed). False, writing nothing, when there is no texture to show.
    bool write(const DepthRange &range, bool fog) const;

protected:
    void engineExitTree() override;

private:
    // The bitmaps and what they hold now: mutable, as the renderer reads the tree as const.
    mutable UploadedRearPlane plane_;
    mutable const Texture *writtenTexture_ = nullptr, *writtenDepthMap_ = nullptr;
    mutable fx12 writtenDepth_ = 0;
    mutable DepthRange writtenRange_;
    mutable bool writtenFog_ = false;
};
