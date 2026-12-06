// Sprites drawn through 3D (docs/learning/3d.html, section 5g): the renderer turns some of the main
// engine's sprites into textured squares ("quads") for the 3D engine, when the screen shows 3D.
// This holds the frame's quads, in screen space, and writes them into the geometry command list.
//
// The view: an orthographic projection with 1 unit = 128 pixels, so a vertex (4.12, within -8 .. 8)
// reaches 1024 pixels either side of the screen at 1/32 of a pixel:
//
//     clip x = x - 1        (0 .. 2 units: the screen's 256 pixels)
//     clip y = 1 - y * 4/3  (0 .. 1.5 units: its 192, downwards)
//     clip z = z            (depth: the frontmost quad nearest)
//
// The viewport is the whole screen, so the edges between pixels fall on whole units / 128 and a
// quad of an unturned sprite covers whole pixels, one texel each.
//
// Order: quads are added front to back (the renderer's sort) and written back to front. Each gets
// its own depth, one step (1/4096) apart, from just behind the near plane: in front of any mesh but
// one closer than about 0.1 unit to a camera with zNear 0.1. Opaque quads are kept by the depth test;
// translucent ones are blended in list order (the stage's SWAP_BUFFERS uses manual sorting while
// quads are drawn) and each gets a polygon ID of its own in turn (1..63), because the DS doesn't blend
// a translucent pixel over one of the same ID.
//
// Costs: about 13 words of commands a quad, more when its texture or attributes differ from the
// quad before (a new Begin); 1 polygon and 4 vertices.

#pragma once

#include "duality/core/math/linalg/projection.h"
#include "duality/core/math/linalg/transform.h"

#include <cstdint>

class GeometryList;

struct SpriteQuad
{
    // Corners in 1/32 pixel (4.12 vertex units): the image's top-left, top-right, bottom-right,
    // bottom-left as the node's transform places them.
    int16_t x[4], y[4];
    uint16_t width, height;  // the image's size in texels (texture coordinates 0 .. size)
    uint32_t image;          // TEXIMAGE_PARAM (the frame's)
    uint32_t palette;        // PLTT_BASE
    uint16_t colour;         // the vertex colour: the tint (rgb15; white leaves the texture as it is)
    uint8_t alpha;           // 1..31 (31 opaque)
    bool highlight = false;  // overbright: highlight mode, the toon table entry at the colour's red added
};

class SpriteQuads
{
public:
    static constexpr int MAX = 512;
    // Words a quad may take at most (the renderer checks the list has room before choosing one).
    static constexpr int MAX_WORDS_PER_QUAD = 20;
    // Words written once before the quads (the projection and matrices).
    static constexpr int SETUP_WORDS = 24;

    void clear() { count_ = 0; }
    bool full() const { return count_ == MAX; }
    int count() const { return count_; }
    const SpriteQuad &operator[](int i) const { return quads_[i]; }
    void add(const SpriteQuad &quad); // front to back; panics past MAX (check full())

    // The corners of a width x height image centred on `global`'s origin (rounded to whole pixels,
    // as a hardware sprite's is), shifted by (shiftX, shiftY) pixels into the screen. False when a
    // corner is beyond 1024 pixels of the screen (not drawable) or the quad misses the screen.
    static bool place(const Transform2D &global, int width, int height, int shiftX, int shiftY, SpriteQuad &out);

    // Writes the quads into `list`, back to front, after the matrices they need. Leaves the
    // projection and position matrices changed and the primitive ended.
    void emit(GeometryList &list) const;

    static constexpr Projection projection()
    {
        Projection p;
        p.x = {1, 0, 0, 0};
        p.y = {0, fx12::fromRaw(-5461), 0, 0}; // -4/3
        p.z = {0, 0, 1, 0};
        // y's offset one step over 1: the geometry engine truncates products (toward minus infinity) and
        // the viewport rounds down, so an edge exactly on a pixel row would land a row low. With the step
        // (and -4/3 rounded towards 0) every edge lands on its row or up to 1/30 pixel above it.
        p.w = {-1, fx12::fromRaw(4097), 0, 1};
        return p;
    }
    static constexpr int32_t FRONT_Z = -4000; // the frontmost quad's z (raw 4.12): just behind the near plane

private:
    SpriteQuad quads_[MAX];
    int count_ = 0;
};
