#include "editor/project/game_folder/asset_report.h"

#include "duality/nodes/servers/physics_server3d.h" // DL_NEAR_PIECES
#include "duality/platform/three_d/geometry_list.h"     // GX_MAX_POLYGONS, GX_MAX_VERTICES

#include <cstdio>

namespace {

constexpr int SPRITE_VRAM = 128 * 1024; // sprite tiles per screen (docs/learning/art.html)
constexpr int BACKGROUND_TILES = 1024;          // background tiles per screen, 8bpp, 64 B each
constexpr double LONG_EFFECT = 3.0;     // seconds: past this, music is usually smaller

std::string format(const char *f, double a)
{
    char text[64];
    std::snprintf(text, sizeof text, f, a);
    return text;
}

std::string percent(double part, double whole) { return format(whole > 0 ? "%.1f %%" : "-", 100.0 * part / whole); }

// The default 3D recipe's memory (platform/vram_recipe.h, "3D"): one 128 KB texture slot and
// bank G's 16 KB of texture palettes.
constexpr int TEXTURE_SLOT = 128 * 1024;
constexpr int DEFAULT_TEXTURE_PALETTES = 16 * 1024;

const char *formatWhy(TexelFormat f)
{
    switch (f)
    {
    case TexelFormat::A3I5:          return "32 colours, 8 levels of transparency per texel";
    case TexelFormat::A5I3:          return "8 colours, 32 levels of transparency per texel";
    case TexelFormat::Palette4:      return "4 colours, 2 bits a texel";
    case TexelFormat::Palette16:     return "16 colours, 4 bits a texel";
    case TexelFormat::Palette256:    return "256 colours, 8 bits a texel";
    case TexelFormat::Compressed4x4: return "compressed: 3 bits a texel, colours per 4x4 block";
    case TexelFormat::Direct:        return "any colour, 16 bits a texel, no palette";
    }
    return "";
}

// The 3D form's facts (texture_3d_converter.h).
void addTexture3DFacts(const BakedTexture3D &t, AssetReport &r)
{
    r.facts.push_back({"3D format", std::string(texelFormatName(t.format)) + " (" + formatWhy(t.format) + ")"});
    std::string size = std::to_string(t.width) + " x " + std::to_string(t.height);
    if (t.width != t.artWidth || t.height != t.artHeight)
        size += " (the image is " + std::to_string(t.artWidth) + " x " + std::to_string(t.artHeight) +
                ", padded with transparency)";
    if (t.frameCount > 1)
        size += ", " + std::to_string(t.frameCount) + " frames";
    r.facts.push_back({"3D size", size});
    std::string colours = std::to_string(t.palette.size()) + " palette entries, " +
                          byteSize(uint64_t(t.paletteBytes())) + ", " +
                          percent(t.paletteBytes(), DEFAULT_TEXTURE_PALETTES) + " of the 3D recipe's 16 KB";
    if (t.reducedFrom > 0)
        colours += "; reduced from " + std::to_string(t.reducedFrom) + " colours";
    if (t.format != TexelFormat::Direct)
        r.facts.push_back({"3D palette", colours});
    std::string vram = byteSize(uint64_t(t.vramBytes()));
    if (t.format == TexelFormat::Compressed4x4)
        vram += " (" + byteSize(uint64_t(t.frameCount) * uint64_t(t.texelBytesPerFrame())) + " texels + " +
                byteSize(uint64_t(t.frameCount) * uint64_t(t.blockIndexBytesPerFrame())) + " block indices in slot 1)";
    vram += ", " + percent(t.vramBytes(), TEXTURE_SLOT) + " of a 128 KB texture slot";
    r.facts.push_back({"3D VRAM", vram});

    if (t.format == TexelFormat::Compressed4x4)
        r.warnings.push_back("Compressed4x4 needs texture slot 1: the recipes 3DBigTextures and 3DAllVram have it, "
                             "the default 3D recipe doesn't.");
    if (t.reducedFrom > 0)
        r.warnings.push_back("The image has " + std::to_string(t.reducedFrom) + " colours, more than " +
                             texelFormatName(t.format) + " holds: they were reduced (format3d: Compressed4x4 or "
                             "Direct keep more).");
    if (t.translucentTexels > 0 && !hasTexelAlpha(t.format))
        r.warnings.push_back(std::to_string(t.translucentTexels) + " translucent texels became opaque or transparent: " +
                             texelFormatName(t.format) + " has no per-texel transparency (A3I5 and A5I3 do).");
    if (t.width != t.artWidth || t.height != t.artHeight)
        r.warnings.push_back("Padded to a power of two: repeating (tiling) this texture shows the transparent padding.");
}

} // namespace

std::string byteSize(uint64_t bytes)
{
    if (bytes < 1024)
        return std::to_string(bytes) + " B";
    if (bytes < 1024 * 1024)
        return bytes % 1024 == 0 ? std::to_string(bytes / 1024) + " KB" : format("%.1f KB", double(bytes) / 1024);
    return format("%.1f MB", double(bytes) / (1024.0 * 1024.0));
}

AssetReport artReport(const BakedArt &art)
{
    AssetReport r;
    const int colours = int(art.palette.size());
    const bool bpp4 = art.format == SpriteFormat::Bpp4;
    if (!art.has2D)
        r.facts.push_back({"Kind", "3D texture only (import settings \"use\": \"3d\"): no sprite or background"});
    else if (art.ninePatch)
    {
        const NinePatchData &p = *art.ninePatch;
        r.facts.push_back({"Kind", std::to_string(art.width) + " x " + std::to_string(art.height) +
                                       " nine-patch for a NinePatchRect, margins " + std::to_string(p.left) + " " +
                                       std::to_string(p.top) + " " + std::to_string(p.right) + " " +
                                       std::to_string(p.bottom) + " (left, top, right, bottom)"});
        r.facts.push_back({"Colours", std::to_string(colours) + (bpp4 ? ", 4bpp (a 16-colour palette)"
                                                                      : ", 8bpp (an extended palette)")});
        const int all = p.blocks * SPRITE_BLOCK_BYTES;
        r.facts.push_back({"VRAM", byteSize(uint64_t(all)) + " (corners, and edges and centre in pieces 8 to 64 "
                                   "long), " + percent(all, SPRITE_VRAM) + " of a screen's 128 KB"});
    }
    else if (art.background)
    {
        r.facts.push_back({"Kind", std::to_string(art.width) + " x " + std::to_string(art.height) +
                                       " background (an image layer: Background2D)"});
        r.facts.push_back({"Colours", std::to_string(colours) + ", 8bpp (an extended background palette)"});
        r.facts.push_back({"Tiles", std::to_string(art.tileCount) + " distinct of " + std::to_string(art.cellsWide() * art.cellsHigh()) +
                                        " cells; " + percent(art.tileCount, BACKGROUND_TILES) + " of a screen's 1024"});
        r.facts.push_back({"VRAM", byteSize(uint64_t(art.tileCount) * 64) + " of tiles"});
        if (art.tileCount > BACKGROUND_TILES * 3 / 4)
            r.warnings.push_back("Uses most of a screen's background tiles: two image layers can't both show "
                                 "pictures this detailed on one screen.");
    }
    else
    {
        std::string kind = std::to_string(art.width) + " x " + std::to_string(art.height) + " sprite";
        if (art.artWidth != art.width || art.artHeight != art.height)
            kind += " (the image is " + std::to_string(art.artWidth) + " x " + std::to_string(art.artHeight) + ")";
        r.facts.push_back({"Kind", kind});
        r.facts.push_back({"Colours", std::to_string(colours) + (bpp4 ? ", 4bpp (a 16-colour palette)"
                                                                      : ", 8bpp (an extended palette)")});
        std::string frames = std::to_string(art.frameCount);
        if (!art.animations.empty())
        {
            frames += "; animations:";
            for (size_t i = 0; i < art.animations.size(); i++)
                frames += (i ? ", " : " ") + art.animations[i].name + " (" + std::to_string(art.animations[i].count) + ")";
        }
        r.facts.push_back({"Frames", frames});
        const int perFrame = art.bytesPerFrame(), all = perFrame * art.frameCount;
        r.facts.push_back({"VRAM", byteSize(uint64_t(all)) +
                                       (art.frameCount > 1 ? " (" + std::to_string(art.frameCount) + " frames of " +
                                                                 byteSize(uint64_t(perFrame)) + ")"
                                                           : "") +
                                       ", " + percent(all, SPRITE_VRAM) + " of a screen's 128 KB"});
        if (!bpp4)
            r.warnings.push_back(std::to_string(colours) + " colours make it 8bpp: 15 or fewer would halve its VRAM.");
        const int used = art.artWidth * art.artHeight, size = art.width * art.height;
        if (size > 0 && used * 2 < size)
            r.warnings.push_back("Most of the sprite is padding (" + percent(size - used, size) +
                                 "): the hardware's sizes are 8, 16, 32 and 64 pixels a side.");
    }
    if (art.has2D && art.partialAlphaPixels > 0)
        r.warnings.push_back(std::to_string(art.partialAlphaPixels) +
                             " half-transparent pixels are drawn opaque: sprites have no per-pixel alpha.");
    if (art.texture3D)
        addTexture3DFacts(*art.texture3D, r);
    return r;
}

AssetReport effectReport(const Pcm &source, const Pcm &converted)
{
    AssetReport r;
    r.facts.push_back({"Kind", "Sound effect"});
    r.facts.push_back({"Length", format("%.2f s", source.seconds())});
    std::string rate = std::to_string(converted.rate) + " Hz, mono, 16-bit";
    if (converted.rate != source.rate)
        rate += " (from " + std::to_string(source.rate) + " Hz)";
    r.facts.push_back({"Converted", rate});
    r.facts.push_back({"ROM", byteSize(uint64_t(converted.samples.size()) * 2)});
    if (source.seconds() > LONG_EFFECT)
        r.warnings.push_back("Long for an effect: as music (a tracker module), it would take far less ROM.");
    return r;
}

AssetReport streamReport(double seconds, int sourceRate, int rate, int channels)
{
    AssetReport r;
    r.facts.push_back({"Kind", "Music (a recording, streamed from the ROM's files)"});
    r.facts.push_back({"Length", format("%.2f s", seconds)});
    std::string converted = std::to_string(rate) + " Hz, " + (channels == 2 ? "stereo" : "mono") + ", IMA-ADPCM";
    if (rate != sourceRate)
        converted += " (from " + std::to_string(sourceRate) + " Hz)";
    r.facts.push_back({"Converted", converted});
    const uint64_t frames = uint64_t(seconds * rate + 0.5);
    const uint64_t perBlock = channels == 2 ? 1016 : 2040; // stream_format::framesPerBlock
    r.facts.push_back({"ROM", byteSize(32 + (frames + perBlock - 1) / perBlock * 1024)});
    r.facts.push_back({"RAM", "32 KB while it plays (the stream's ring)"});
    return r;
}

AssetReport musicReport(uint64_t fileBytes)
{
    AssetReport r;
    r.facts.push_back({"Kind", "Music (a tracker module, played by Maxmod)"});
    r.facts.push_back({"ROM", byteSize(fileBytes)});
    return r;
}

AssetReport modelReport(const ConvertedModel &model)
{
    AssetReport r;
    const ModelReport &m = model.report;
    r.facts.push_back({"Polygons", std::to_string(m.polygons) + " in one draw of its scene, " +
                                       percent(m.polygons, GX_MAX_POLYGONS) + " of the DS's 2048 a frame"});
    r.facts.push_back({"Vertices", std::to_string(m.vertices) + ", " + percent(m.vertices, GX_MAX_VERTICES) +
                                       " of the 6144 a frame"});
    size_t surfaces = 0;
    for (const ConvertedMesh &mesh : model.meshes)
        surfaces += mesh.surfaces.size();
    r.facts.push_back({"Meshes", std::to_string(model.meshes.size()) + (model.meshes.size() == 1 ? " mesh, " : " meshes, ") +
                                     std::to_string(surfaces) + (surfaces == 1 ? " surface" : " surfaces") +
                                     " (a surface per material)"});
    r.facts.push_back({"ROM", byteSize(uint64_t(m.commandBytes)) + " of geometry commands, sent from the ROM's copy "
                                                                   "in main RAM each frame"});
    if (!model.textureNames.empty() || m.textureBytes > 0)
        r.facts.push_back({"Textures", std::to_string(model.textureNames.size()) + ", " +
                                           byteSize(uint64_t(m.textureBytes)) + " of texture memory (" +
                                           percent(m.textureBytes, TEXTURE_SLOT) + " of a 128 KB slot) and " +
                                           byteSize(uint64_t(m.paletteBytes)) + " of palettes while it is shown"});
    if (!model.materials.empty())
        r.facts.push_back({"Materials", std::to_string(model.materials.size()) +
                                            " (materials/" + model.name + "/NAME.material.json replaces one)"});
    if (!model.collisionMeshes.empty())
        r.facts.push_back({"Collision", "at most " + std::to_string(m.collisionTrianglesNearABody) +
                                            " triangles near one body, of the " + std::to_string(DL_NEAR_PIECES) +
                                            " the engine takes (\"collisionBody\" in the import settings sets the "
                                            "body's size)"});
    if (m.polygons > GX_MAX_POLYGONS / 2)
        r.warnings.push_back("One draw takes over half the polygons the DS draws in a frame: lower the polygon "
                             "count in the modelling program (Blender: the Decimate modifier)");
    else if (m.vertices > GX_MAX_VERTICES / 2)
        r.warnings.push_back("One draw takes over half the vertices the DS draws in a frame");
    return r;
}

AssetReport sceneReport(const SceneBudget &b)
{
    AssetReport r;
    if (!b.threeD())
        return r;
    r.facts.push_back({"Polygons", "at most " + std::to_string(b.polygons) + " a frame, " +
                                       percent(b.polygons, GX_MAX_POLYGONS) +
                                       " of the DS's 2048 (every mesh, particle and 3D sprite at once; fewer when "
                                       "culled or hidden)"});
    r.facts.push_back({"Vertices", "at most " + std::to_string(b.vertices) + ", " +
                                       percent(b.vertices, GX_MAX_VERTICES) + " of the 6144 a frame"});
    if (!b.placed.empty())
    {
        std::string slots;
        for (int s = 0; s < 4; s++)
            if ((b.slotMask >> s) & 1)
                slots += (slots.empty() ? "" : "; ") + std::string("slot ") + std::to_string(s) + ": " +
                         byteSize(uint64_t(b.slotBytes[s])) + " of 128 KB";
        r.facts.push_back({"Textures", std::to_string(b.placed.size()) + " in 3D texture memory, " + slots});
        r.facts.push_back({"Palettes", byteSize(uint64_t(b.paletteBytes)) + " of " +
                                           byteSize(uint64_t(b.paletteBytesMapped))});
    }
    r.warnings = b.warnings;
    return r;
}
