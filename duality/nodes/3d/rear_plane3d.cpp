#include "duality/nodes/3d/rear_plane3d.h"

#include "duality/core/assert.h"
#include "duality/render/textures/texture.h"

DL_TYPE(RearPlane3D,
        DL_FIELD(texture),
        DL_FIELD(depthMap),
        DL_FIELD(depth),
        DL_FIELD(scrollX),
        DL_FIELD(scrollY));

namespace {

bool sameRange(const DepthRange &a, const DepthRange &b)
{
    return a.wBuffer == b.wBuffer && a.orthographic == b.orthographic && a.zNear == b.zNear && a.zFar == b.zFar;
}

// Bit 15 of a rear plane depth: the pixel is fogged like a polygon with fog on.
constexpr uint16_t FOGGED = 0x8000;

} // namespace

bool RearPlane3D::write(const DepthRange &range, bool fog) const
{
    const Texture3DData *colours = texture ? texture->texture3D() : nullptr;
    if (!colours)
        return false;
    const Texture3DData *depths = depthMap ? depthMap->texture3D() : nullptr;
    DL_ASSERT(colours->format == TexelFormat::Direct, "RearPlane3D: texture \"%s\" isn't Direct (import settings: "
              "{ \"use\": \"3d\", \"format3d\": \"Direct\" })", texture->name());
    DL_ASSERT(!depthMap || (depths && depths->format == TexelFormat::Palette256),
              "RearPlane3D: depthMap \"%s\" isn't a depth map (import settings: { \"depthMap\": true })",
              depthMap->name());
    if (plane_.colours.current() && plane_.depths.current() && writtenTexture_ == texture &&
        writtenDepthMap_ == depthMap && writtenDepth_ == depth && sameRange(writtenRange_, range) && writtenFog_ == fog)
        return true;
    if (!plane_.colours.current() || !plane_.depths.current())
        plane_ = textures_3d::reserveRearPlane(); // stale after a recipe change: the books were emptied

    // Grey level -> 15-bit depth; with no depth map, entry 0 is `depth` for every pixel.
    uint16_t depthOf[256];
    const uint16_t fogBit = fog ? FOGGED : 0;
    if (depths)
        for (int g = 0; g < 256; g++)
        {
            const int64_t span = int64_t(range.zFar.raw()) - range.zNear.raw();
            const fx12 distance = fx12::fromRaw(int32_t(range.zNear.raw() + span * g / 255));
            depthOf[g] = uint16_t(fog_table::depthAt(distance, range) | fogBit);
        }
    else
        depthOf[0] = uint16_t(fog_table::depthAt(depth, range) | fogBit);

    // Static, so in main RAM: the DS copies it by DMA, which can't read the stack (DTCM).
    static uint16_t colourRow[REAR_PLANE_SIDE], depthRow[REAR_PLANE_SIDE];
    for (int y = 0; y < REAR_PLANE_SIDE; y++)
    {
        // A texture smaller than 256 repeats; its sides are powers of two, so they divide 256.
        // Bytes, not halfwords: art.cpp's arrays have no promised alignment.
        const uint8_t *from = colours->texels + (y & (colours->height - 1)) * colours->width * 2;
        const uint8_t *greys = depths ? depths->texels + (y & (depths->height - 1)) * depths->width : nullptr;
        for (int x = 0; x < REAR_PLANE_SIDE; x++)
        {
            const int at = (x & (colours->width - 1)) * 2;
            colourRow[x] = uint16_t(from[at] | from[at + 1] << 8);
            depthRow[x] = greys ? depthOf[greys[x & (depths->width - 1)]] : depthOf[0];
        }
        textures_3d::writeRearPlane(plane_, y, colourRow, depthRow);
    }
    writtenTexture_ = texture;
    writtenDepthMap_ = depthMap;
    writtenDepth_ = depth;
    writtenRange_ = range;
    writtenFog_ = fog;
    return true;
}

void RearPlane3D::engineExitTree()
{
    textures_3d::releaseRearPlane(plane_);
    plane_ = UploadedRearPlane{};
    writtenTexture_ = writtenDepthMap_ = nullptr;
}
