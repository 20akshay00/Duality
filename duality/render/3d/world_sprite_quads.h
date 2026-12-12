// Sprites standing in the 3D world (G10, Sprite3D): one textured quad each, through the camera's
// projection and the depth test, so a character passes behind a wall and shrinks with distance. Unlike
// `sprite_quads.h` (an orthographic overlay in front of every mesh) these are placed in the camera's
// view, after the renderer has loaded the camera's projection.
//
// Precision. Each quad gets its own position matrix: identity, then a translation to its pivot (the 3D-2
// rule, camera-relative, 1/4096 m), and its corners are sent relative to the pivot in VTX_16's full
// 4.12. A pixel-exact sprite needs this: particles' shared matrix (view coordinates divided by 16) would
// place an edge only to 4 mm, an eighth of a texel at the default pixel size. The cost is 5 words a quad.
// The corners must lie within 8 m of the pivot (VTX_16's range), so a sprite is at most 16 m across.
//
// The matrix changes between BEGIN and END: each vertex is transformed by the matrix current when it is
// sent, as skinned meshes rely on (their packed commands restore a bone's matrix between vertices,
// bone_pose.h). So quads with the same attributes share one BEGIN.

#pragma once

#include "duality/core/math/linalg/vector3.h"

#include <cstdint>

class GeometryList;

// The image's directions in the camera's view (length 1, or the node's scale for its own axes).
struct BillboardAxes
{
    Vector3 across{1, 0, 0}; // the image's x, to the right
    Vector3 upward{0, 1, 0}; // the image's y, to its top
};

// One sprite as the renderer hands it over.
struct WorldSprite
{
    Vector3 pivot;     // the node's origin in the camera's view (camera-relative), metres
    BillboardAxes axes;
    // The image's edges from the pivot along the axes, metres: left, right, bottom, top.
    fx12 left, right, bottom, top;
    uint16_t width, height; // texels drawn (texture coordinates 0 .. size)
    bool flipH = false, flipV = false;
    uint32_t image = 0;     // TEXIMAGE_PARAM (the frame's); 0: untextured
    uint32_t palette = 0;   // PLTT_BASE
    uint16_t colour = 0x7FFF; // the vertex colour: the tint (rgb15)
    uint8_t alpha = 31;     // 1..31 (31 opaque)
    uint8_t id = 0;         // polygon ID
    bool fog = true;
};

// A frame's Sprite3D quads.
struct SpriteQuadCounts
{
    int quads = 0;
    int begins = 0;
    int leftOut = 0; // behind the camera, larger than 16 m, fully transparent, or no room left in the list
};

// The state shared by the quads written in a row: what was sent last, so a run of sprites of one look
// shares a BEGIN. Start one per run; finish() ends the primitive.
class WorldSpriteWriter
{
public:
    // The list must have this much room for one more (26 words for a quad like the one before it, up to
    // 38 with a new texture, palette and attributes).
    static constexpr int MAX_WORDS_PER_QUAD = 40;

    explicit WorldSpriteWriter(GeometryList &list) : list_(list) {}

    // The four corners, relative to the pivot: top-left, top-right, bottom-right, bottom-left of the image
    // as seen (before flipping the texture).
    static void corners(const WorldSprite &s, Vector3 out[4]);

    // Writes one quad. False (nothing written) when it is behind the camera, a corner is more than 8 m from
    // the pivot, it is fully transparent, or the list has no room.
    bool add(const WorldSprite &s);
    // Ends the primitive if one is open. Leaves the position matrix changed.
    void finish();

    int quads() const { return quads_; }
    int begins() const { return begins_; }
    int leftOut() const { return leftOut_; }

private:
    GeometryList &list_;
    bool open_ = false, matrixMode_ = false;
    uint32_t sentAttributes_ = 0, sentImage_ = 0, sentPalette_ = 0;
    int quads_ = 0, begins_ = 0, leftOut_ = 0;
};
