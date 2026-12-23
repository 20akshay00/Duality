#include "duality/core/math/scalar/intrinsics.h"
DL_ARM_FILE // per particle: its place in the view, 64-bit products

#include "duality/render/3d/particles/particle_quads.h"

#include "duality/platform/three_d/geometry_list.h"
#include "duality/render/textures/texture.h"

namespace particle_quads {

namespace {

constexpr int32_t FAR_LIMIT = 120 * 4096; // view coordinates past this don't fit VTX_16 after the shift

struct Writer
{
    const ParticleEmitter &emitter;
    const ParticleLayerData &data;
    const Transform3D &toView;
    const ParticleTexture &texture;
    GeometryList &list;
    Writer(const ParticleEmitter &e, const ParticleLayerData &d, const Transform3D &v, const ParticleTexture &t,
           GeometryList &l)
        : emitter(e), data(d), toView(v), texture(t), list(l)
    {
    }
    GxPolygonAttributes attributes;
    Vector3 axisA = Vector3::RIGHT, axisB = Vector3::UP; // the square's sides in the view (Camera, Ground); Velocity works its own out
    bool open = false;
    uint32_t sentAttributes = 0, sentImage = 0;
    ParticleQuadCounts counts;

    int frameCount = 0; // 0: untextured
    uint32_t texCoords[4] = {}; // the corners' TEXCOORD words, once the size is known (setSize)

    void setSize(int width, int height) // in texels; coordinates in 1/16 texel
    {
        texCoords[0] = gxTexCoord(0, 0);
        texCoords[1] = gxTexCoord(width * 16, 0);
        texCoords[2] = gxTexCoord(width * 16, height * 16);
        texCoords[3] = gxTexCoord(0, height * 16);
    }

    uint32_t imageOf(const Particle &p) const
    {
        if (frameCount == 0)
            return 0;
        int f = data.firstFrame + emitter.frameOf(p);
        if (f >= frameCount)
            f = frameCount - 1;
        return texture.texture->quadImage(f);
    }

    // One quad; false when it was left out.
    bool add(const Particle &p, uint8_t alpha, uint8_t id)
    {
        const Vector3 c = toView * p.position;
        if (c.z.raw() >= 0 || c.z.raw() < -FAR_LIMIT || c.x.raw() > FAR_LIMIT || c.x.raw() < -FAR_LIMIT ||
            c.y.raw() > FAR_LIMIT || c.y.raw() < -FAR_LIMIT || list.wordsLeft() < MAX_WORDS_PER_QUAD + 1)
        {
            counts.leftOut++;
            return false;
        }
        const fx12 half = fx12::fromRaw(data.size.valueAt(p.age) / 2);
        Vector3 a = axisA * half, b = axisB * half;
        if (data.align == ParticleAlign::Velocity)
        {
            // Along the velocity as the camera sees it (x, y of the view), stretched by its speed there.
            const Vector3 v = toView.applyBasis(p.velocity);
            const int64_t lengthSquared = int64_t(v.x.raw()) * v.x.raw() + int64_t(v.y.raw()) * v.y.raw();
            const fx12 length = fx12::fromRaw(int32_t(hw::sqrt64(uint64_t(lengthSquared))));
            if (length.raw() > 16)
            {
                const Vector3 along = Vector3{v.x / length, v.y / length, 0};
                const fx12 halfAlong = half + data.stretch * length / 2;
                a = along * halfAlong;
                b = Vector3{-along.y, along.x, 0} * half;
            }
        }

        GxPolygonAttributes attr = attributes;
        attr.alpha = alpha;
        attr.id = id;
        const uint32_t encoded = gxPolygonAttributes(attr);
        const uint32_t image = imageOf(p);
        if (!open || image != sentImage)
        {
            list.textureImage(image);
            sentImage = image;
        }
        if (!open || encoded != sentAttributes)
        {
            list.add(GxCommand::PolygonAttributes, &encoded);
            list.begin(GxPrimitive::Quads);
            counts.begins++;
            open = true;
            sentAttributes = encoded;
        }

        // Top left, top right, bottom right, bottom left (texCoords: the same order).
        const Vector3 corners[4] = {c - a + b, c + a + b, c + a - b, c - a - b};
        uint32_t words[8];
        for (int k = 0; k < 4; k++)
        {
            words[2 * k] = gxVertex16XY(corners[k].x.raw() >> VERTEX_SHIFT, corners[k].y.raw() >> VERTEX_SHIFT);
            words[2 * k + 1] = gxVertex16Z(corners[k].z.raw() >> VERTEX_SHIFT);
        }
        list.colouredQuad(emitter.colourOf(p), texCoords, words);
        counts.quads++;
        return true;
    }
};

} // namespace

ParticleQuadCounts write(ParticleEmitter &emitter, const Transform3D &toView, const ParticleTexture &texture,
                         bool fog, GeometryList &list)
{
    if (!emitter.data() || emitter.alive() == 0)
        return {};
    const ParticleLayerData &d = *emitter.data();
    const int startWords = list.wordCount();

    Writer w(emitter, d, toView, texture, list);
    w.attributes.lights = 0;
    w.attributes.front = w.attributes.back = true;
    w.attributes.fog = fog;
    if (const Texture *t = texture.texture; t && t->quadReady())
    {
        w.frameCount = t->frameCount();
        const Texture3DData *stored = t->texture3D();
        w.setSize(stored ? stored->artWidth : t->width(), stored ? stored->artHeight : t->height());
        list.paletteBase(t->quadPalette());
    }
    else
        w.setSize(8, 8);
    if (d.align == ParticleAlign::Ground)
    {
        w.axisA = toView.basis.x;
        w.axisB = -toView.basis.z;
    }

    list.matrixMode(GxMatrixMode::PositionVector);
    list.matrixIdentity();
    list.matrixScale(Vector3{1 << VERTEX_SHIFT, 1 << VERTEX_SHIFT, 1 << VERTEX_SHIFT});

    Particle *particles = emitter.storage();
    const int alive = emitter.alive();
    if (d.blend == ParticleBlend::Cutout)
    {
        for (int i = 0; i < alive; i++)
            w.add(particles[i], 31, d.idFirst);
    }
    else if (d.idFirst != d.idLast)
    {
        int id = d.idFirst;
        for (int i = 0; i < alive; i++)
        {
            const int alpha = d.alpha.valueAt(particles[i].age);
            if (alpha < 1)
            {
                w.counts.leftOut++;
                continue;
            }
            if (w.add(particles[i], uint8_t(alpha > 31 ? 31 : alpha), uint8_t(id)))
                id = id == d.idLast ? d.idFirst : id + 1;
        }
    }
    else
    {
        for (int i = 0; i < alive; i++)
            particles[i].unused = uint8_t(alphaLevel(d.alpha.valueAt(particles[i].age)));
        for (int level = 1; level <= 8; level++)
            for (int i = 0; i < alive; i++)
                if (particles[i].unused == level)
                    w.add(particles[i], uint8_t(levelAlpha(level)), d.idFirst);
        for (int i = 0; i < alive; i++)
            if (particles[i].unused == 0)
                w.counts.leftOut++;
    }
    if (w.open)
        list.end();
    w.counts.words = list.wordCount() - startWords;
    return w.counts;
}

} // namespace particle_quads
