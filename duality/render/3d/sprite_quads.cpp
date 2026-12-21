#include "duality/render/3d/sprite_quads.h"

#include "duality/core/assert.h"
#include "duality/platform/three_d/geometry_list.h"

void SpriteQuads::add(const SpriteQuad &quad)
{
    DL_ASSERT(count_ < MAX, "more than %d sprites drawn as quads", MAX);
    quads_[count_++] = quad;
}

bool SpriteQuads::place(const Transform2D &global, int width, int height, int shiftX, int shiftY, SpriteQuad &out)
{
    const int64_t ox = int64_t(global.origin.x.roundToInt() - shiftX) * 32;
    const int64_t oy = int64_t(global.origin.y.roundToInt() - shiftY) * 32;
    const int hw = width / 2, hh = height / 2;
    const int u[4] = {-hw, hw, hw, -hw}, v[4] = {-hh, -hh, hh, hh};
    int64_t minX = INT64_MAX, maxX = INT64_MIN, minY = INT64_MAX, maxY = INT64_MIN;
    for (int i = 0; i < 4; i++)
    {
        // fx12 pixels to 1/32 pixel: >> 7, rounded.
        const int64_t x = ox + ((int64_t(global.a.raw()) * u[i] + int64_t(global.b.raw()) * v[i] + 64) >> 7);
        const int64_t y = oy + ((int64_t(global.c.raw()) * u[i] + int64_t(global.d.raw()) * v[i] + 64) >> 7);
        if (x < INT16_MIN || x > INT16_MAX || y < INT16_MIN || y > INT16_MAX)
            return false;
        out.x[i] = int16_t(x);
        out.y[i] = int16_t(y);
        minX = x < minX ? x : minX;
        maxX = x > maxX ? x : maxX;
        minY = y < minY ? y : minY;
        maxY = y > maxY ? y : maxY;
    }
    out.width = uint16_t(width);
    out.height = uint16_t(height);
    return maxX > 0 && minX < 256 * 32 && maxY > 0 && minY < 192 * 32;
}

void SpriteQuads::emit(GeometryList &list) const
{
    if (count_ == 0)
        return;
    list.matrixMode(GxMatrixMode::Projection);
    list.matrixLoad(projection().toGx());
    list.matrixMode(GxMatrixMode::PositionVector);
    list.matrixIdentity();

    bool open = false;
    uint32_t image = 0, palette = 0, attributes = 0;
    int nextId = 1;
    for (int i = count_ - 1; i >= 0; i--) // back to front
    {
        const SpriteQuad &q = quads_[i];
        GxPolygonAttributes a;
        a.lights = 0;
        a.front = a.back = true; // a flipped sprite turns its back to the view
        a.alpha = q.alpha;
        if (q.highlight)
            a.mode = GxPolygonMode::ToonHighlight;
        if (q.alpha < 31)
        {
            a.id = uint8_t(nextId);
            nextId = nextId == 63 ? 1 : nextId + 1;
        }
        const uint32_t encoded = gxPolygonAttributes(a);
        if (!open || encoded != attributes || q.image != image || q.palette != palette)
        {
            // Polygon attributes take effect at the next Begin; the texture is set with them.
            if (!open || encoded != attributes)
                list.add(GxCommand::PolygonAttributes, &encoded);
            if (!open || q.image != image)
                list.textureImage(q.image);
            if (!open || q.palette != palette)
                list.paletteBase(q.palette);
            list.begin(GxPrimitive::Quads);
            open = true;
            attributes = encoded;
            image = q.image;
            palette = q.palette;
        }
        const int32_t z = FRONT_Z + i; // the frontmost (i = 0) nearest
        const int32_t s[4] = {0, q.width * 16, q.width * 16, 0}, t[4] = {0, 0, q.height * 16, q.height * 16};
        list.color(q.colour);
        for (int k = 0; k < 4; k++)
        {
            list.texCoord(s[k], t[k]);
            if (k == 0)
            {
                const uint32_t p[2] = {gxVertex16XY(q.x[0], q.y[0]), gxVertex16Z(z)};
                list.add(GxCommand::Vertex16, p);
            }
            else
                list.vertexXY(q.x[k], q.y[k]);
        }
    }
    list.end();
}
