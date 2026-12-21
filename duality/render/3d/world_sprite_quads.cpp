#include "duality/render/3d/world_sprite_quads.h"

#include "duality/platform/three_d/geometry_list.h"

#include <algorithm>
#include <initializer_list>

void WorldSpriteWriter::corners(const WorldSprite &s, Vector3 out[4])
{
    const Vector3 l = s.axes.across * s.left, r = s.axes.across * s.right;
    const Vector3 b = s.axes.upward * s.bottom, t = s.axes.upward * s.top;
    out[0] = l + t;
    out[1] = r + t;
    out[2] = r + b;
    out[3] = l + b;
}

bool WorldSpriteWriter::add(const WorldSprite &s)
{
    Vector3 c[4];
    corners(s, c);
    int32_t reach = 0; // the farthest a corner is from the pivot along any axis
    for (const Vector3 &v : c)
        for (const int32_t k : {v.x.raw(), v.y.raw(), v.z.raw()})
            reach = std::max(reach, k < 0 ? -k : k);
    // Behind the camera (no corner can reach in front), beyond VTX_16, see-through or no room.
    if (s.pivot.z.raw() >= reach || !gxVertex16Fits(reach) || s.alpha == 0 ||
        list_.wordsLeft() < MAX_WORDS_PER_QUAD + 1)
    {
        leftOut_++;
        return false;
    }

    GxPolygonAttributes a;
    a.lights = 0;
    a.front = a.back = true;
    a.fog = s.fog;
    a.alpha = s.alpha;
    a.id = s.id;
    const uint32_t attributes = gxPolygonAttributes(a);

    if (!matrixMode_)
    {
        list_.matrixMode(GxMatrixMode::PositionVector);
        matrixMode_ = true;
    }
    list_.matrixIdentity();
    list_.matrixTranslate(s.pivot);
    if (!open_ || s.image != sentImage_)
        list_.textureImage(sentImage_ = s.image);
    if (s.image && (!open_ || s.palette != sentPalette_))
        list_.paletteBase(sentPalette_ = s.palette);
    if (!open_ || attributes != sentAttributes_)
    {
        if (open_)
            list_.end();
        list_.add(GxCommand::PolygonAttributes, &attributes);
        list_.begin(GxPrimitive::Quads);
        sentAttributes_ = attributes;
        open_ = true;
        begins_++;
    }

    // Texture coordinates in 1/16 texel; a flip swaps the edges.
    const int32_t w = s.width * 16, h = s.height * 16;
    const int32_t sLeft = s.flipH ? w : 0, sRight = s.flipH ? 0 : w;
    const int32_t tTop = s.flipV ? h : 0, tBottom = s.flipV ? 0 : h;
    const int32_t sc[4] = {sLeft, sRight, sRight, sLeft};
    const int32_t tc[4] = {tTop, tTop, tBottom, tBottom};
    list_.color(s.colour);
    for (int k = 0; k < 4; k++)
    {
        list_.texCoord(sc[k], tc[k]);
        list_.vertex(c[k]);
    }
    quads_++;
    return true;
}

void WorldSpriteWriter::finish()
{
    if (open_)
        list_.end();
    open_ = false;
}
