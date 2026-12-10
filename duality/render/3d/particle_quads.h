// Particles drawn as quads (3D-21): one emitter's living particles written into the frame's geometry
// list, after the renderer has loaded the camera's projection.
//
// No matrix per particle. The CPU turns each centre into the camera's view (`toView`: the 3D-2 rule,
// camera-relative) and sends the four corners there. The position matrix is a scale by 16 and the
// vertices are sent divided by 16: a VTX_16 vertex holds only -8 .. 8, and particles may be up to 128 m
// away; the cost is precision, 1/256 m (4 mm).
//
// Polygon IDs and BEGINs. A translucent pixel isn't drawn over a translucent pixel of the same polygon ID,
// and POLYGON_ATTR (which holds the ID and the alpha) only takes effect at the next BEGIN:
//   - a layer with one ID (idFirst == idLast): overlapping particles don't build up (a cloud reads as one
//     sheet); alphas are rounded to 8 levels and drawn level by level, at most 8 BEGINs per layer;
//   - a layer with a range of IDs: each particle takes the next, so overlaps blend, and each costs its own
//     POLYGON_ATTR and BEGIN (and keeps its full 32 alpha levels).
// A Cutout layer is opaque: one ID (idFirst), no blending, one BEGIN.
// A new frame of the texture needs no BEGIN: TEXIMAGE_PARAM applies to each polygon as it is completed
// (GBATEK; the PC model does the same), so it is sent between two quads of one BEGIN.

#pragma once

#include "duality/core/math/linalg/transform3d.h"
#include "duality/render/3d/particle_emitter.h"

#include <cstdint>

class GeometryList;

// The effects atlas as the drawing needs it: each frame's TEXIMAGE_PARAM (texture coordinates used as
// they are, no texture matrix), the palette, and a frame's size in texels. No frames: untextured squares.
struct ParticleTexture
{
    const uint32_t *frameImages = nullptr;
    int frameCount = 0;
    uint32_t palette = 0;
    uint16_t width = 8, height = 8;
};

struct ParticleQuadCounts
{
    int quads = 0;
    int begins = 0;
    int words = 0;
    int leftOut = 0; // behind the camera, beyond 120 m, fully transparent, or no room left in the list
};

namespace particle_quads {

// Words a quad may take at most (the list must have this much room for one more).
constexpr int MAX_WORDS_PER_QUAD = 20;
// Vertices are sent divided by this (the position matrix scales them back).
constexpr int VERTEX_SHIFT = 4;

// Writes `emitter`'s living particles. `toView` takes the particles' space (the world, or the node's
// space for local particles) into the camera's view. Leaves the position matrix changed and the
// primitive ended. Uses each particle's `unused` byte as scratch (its alpha level).
ParticleQuadCounts write(ParticleEmitter &emitter, const Transform3D &toView, const ParticleTexture &texture,
                         bool fog, GeometryList &list);

// The 8 alpha levels a one-ID layer is drawn in: 0 (left out) for alpha 0..1, else 3, 7, .. 31.
constexpr int alphaLevel(int alpha) { return alpha < 2 ? 0 : (alpha >> 2) + 1; }
constexpr int levelAlpha(int level) { return level * 4 - 1; }

} // namespace particle_quads
