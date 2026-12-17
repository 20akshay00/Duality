#include "duality/asset_pipeline/art/texture_3d_converter.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <random>
#include "duality/asset_pipeline/project/utf8_path.h"

extern "C"
{
#include "third_party/ptexconv/src/texconv.h"
}

namespace
{
// 8-bit alpha -> the hardware's 5-bit level (0 transparent .. 31 opaque), rounded.
int alpha5(uint8_t a) { return (a * 31 + 127) / 255; }
int alpha3(uint8_t a) { return (a * 7 + 127) / 255; }

// Whether a texel shows in this format: by level for formats with per-texel alpha, else at 50 %.
bool visible(Rgba c, TexelFormat f) { return hasTexelAlpha(f) ? alpha5(c.a) > 0 : c.a >= 128; }

// The image's frames padded to width x height (transparent), top-left.
std::vector<std::vector<Rgba>> padFrames(const ArtImage &image, int width, int height)
{
    std::vector<std::vector<Rgba>> frames;
    for (const std::vector<Rgba> &src : image.frames)
    {
        std::vector<Rgba> dst(size_t(width) * size_t(height));
        for (int y = 0; y < image.height; y++)
            for (int x = 0; x < image.width; x++)
                dst[size_t(y) * size_t(width) + size_t(x)] = src[size_t(y) * size_t(image.width) + size_t(x)];
        frames.push_back(std::move(dst));
    }
    return frames;
}

// Distinct rgb15 colours of the texels that show in `format`, sorted; and whether any doesn't.
std::vector<uint16_t> colours(const std::vector<std::vector<Rgba>> &frames, TexelFormat format, bool &anyHidden)
{
    std::vector<uint16_t> out;
    anyHidden = false;
    for (const std::vector<Rgba> &frame : frames)
        for (Rgba c : frame)
        {
            if (visible(c, format))
                out.push_back(toRgb15(c));
            else
                anyHidden = true;
        }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

// The format chosen when the import settings name none (texture_3d_converter.h, step 3).
TexelFormat automaticFormat(const std::vector<std::vector<Rgba>> &frames, int translucent)
{
    bool hidden = false;
    if (translucent > 0)
        return colours(frames, TexelFormat::A5I3, hidden).size() <= 8 ? TexelFormat::A5I3 : TexelFormat::A3I5;
    const size_t n = colours(frames, TexelFormat::Palette256, hidden).size() + (hidden ? 1 : 0);
    return n <= 4 ? TexelFormat::Palette4 : n <= 16 ? TexelFormat::Palette16 : TexelFormat::Palette256;
}

// How many palette colours a Compressed4x4 texture may use: ptexconv's command-line rule
// (8 * sqrt(area) up to 128x128, then 256 more per doubling of the area), in steps of 16.
int compressed4x4Colours(int width, int height)
{
    const double area = double(width) * double(height);
    const int n = area <= 128.0 * 128.0 ? int(8.0 * std::sqrt(area)) : int(256.0 * (std::log2(area) - 10.0));
    return std::min((n + 15) & ~15, maxPaletteColours(TexelFormat::Compressed4x4));
}

// Step 4: colours fit, packed exactly.
void packExact(const std::vector<std::vector<Rgba>> &frames, const std::vector<uint16_t> &palette, bool anyHidden,
               BakedTexture3D &out)
{
    const TexelFormat f = out.format;
    std::map<uint16_t, int> index;
    out.colour0Transparent = hasTransparentColour0(f) && anyHidden;
    if (out.colour0Transparent)
        out.palette.push_back(0); // entry 0: transparent, never shown
    for (uint16_t c : palette)
    {
        index[c] = int(out.palette.size());
        out.palette.push_back(c);
    }
    if (f == TexelFormat::Direct)
        out.palette.clear();

    const int frameBytes = out.texelBytesPerFrame();
    const int bits = texelBits(f);
    out.texels.assign(size_t(frameBytes) * frames.size(), 0);
    for (size_t fr = 0; fr < frames.size(); fr++)
    {
        uint8_t *dst = out.texels.data() + fr * size_t(frameBytes);
        for (int i = 0; i < out.width * out.height; i++)
        {
            const Rgba c = frames[fr][size_t(i)];
            if (!visible(c, f))
                continue; // 0: transparent in every format (Direct: alpha bit clear)
            const int v = index[toRgb15(c)];
            switch (f)
            {
            case TexelFormat::Direct:
                dst[i * 2] = uint8_t(toRgb15(c));
                dst[i * 2 + 1] = uint8_t((toRgb15(c) >> 8) | 0x80);
                break;
            case TexelFormat::A3I5: dst[i] = uint8_t(v | alpha3(c.a) << 5); break;
            case TexelFormat::A5I3: dst[i] = uint8_t(v | alpha5(c.a) << 3); break;
            default: // Palette4/16/256: the leftmost texel in the lowest bits
                dst[i * bits / 8] |= uint8_t(v << (i * bits % 8));
                break;
            }
        }
    }
}

// --- The cache of ptexconv's results (setTexture3DCacheFolder) ---------------------------------

std::string &texture3DCacheFolder()
{
    static std::string folder;
    return folder;
}

// Raise when a cached result would no longer be what ptexconv gives: a new ptexconv version, or a
// change to the parameters packWithPtexconv sets or to what it keeps of the result.
constexpr uint32_t TEXTURE_CACHE_FORMAT = 1;

struct TextureCacheHeader
{
    char magic[4];
    uint32_t format, texels, blockIndices, palette, colour0Transparent;
};

// FNV-1a, 64 bits, over everything ptexconv's result depends on.
uint64_t textureCacheKey(const TxConversionParameters &p, const std::vector<COLOR32> &px)
{
    uint64_t h = 0xcbf29ce484222325ull;
    auto mix = [&h](const void *data, size_t size) {
        const auto *b = static_cast<const unsigned char *>(data);
        for (size_t i = 0; i < size; i++)
            h = (h ^ b[i]) * 0x100000001b3ull;
    };
    const uint32_t fields[] = {TEXTURE_CACHE_FORMAT, p.width, p.height, uint32_t(p.fmt), uint32_t(p.c0xp),
                               p.colorEntries, uint32_t(p.threshold), uint32_t(p.balance.balance),
                               uint32_t(p.balance.colorBalance), uint32_t(p.balance.enhanceColors)};
    mix(fields, sizeof fields);
    mix(px.data(), px.size() * sizeof(COLOR32));
    return h;
}

std::filesystem::path textureCachePath(uint64_t key)
{
    char name[32];
    std::snprintf(name, sizeof name, "%016llx.tex3d", static_cast<unsigned long long>(key));
    return utf8Path(texture3DCacheFolder()) / name;
}

// The cached result, if there is one of the expected size.
bool loadCachedTexture(uint64_t key, size_t texelCount, size_t indexCount, BakedTexture3D &out)
{
    std::ifstream in(textureCachePath(key), std::ios::binary);
    TextureCacheHeader h{};
    if (!in.read(reinterpret_cast<char *>(&h), sizeof h) || std::memcmp(h.magic, "DLT3", 4) != 0 ||
        h.format != TEXTURE_CACHE_FORMAT || h.texels != texelCount || h.blockIndices != indexCount)
        return false;
    std::vector<uint8_t> texels(texelCount);
    std::vector<uint16_t> indices(indexCount), palette(h.palette);
    if (!in.read(reinterpret_cast<char *>(texels.data()), std::streamsize(texels.size())) ||
        !in.read(reinterpret_cast<char *>(indices.data()), std::streamsize(indices.size() * 2)) ||
        !in.read(reinterpret_cast<char *>(palette.data()), std::streamsize(palette.size() * 2)))
        return false;
    out.texels = std::move(texels);
    out.blockIndices = std::move(indices);
    out.palette = std::move(palette);
    out.colour0Transparent = h.colour0Transparent != 0;
    return true;
}

// Written to a temporary name and renamed, so a run stopped halfway leaves no partial entry. The
// name is the run's own: the build's runs work in parallel and may store the same texture.
void storeCachedTexture(uint64_t key, const BakedTexture3D &t)
{
    std::error_code ignored;
    std::filesystem::create_directories(utf8Path(texture3DCacheFolder()), ignored);
    const std::filesystem::path path = textureCachePath(key);
    std::filesystem::path partial = path;
    partial += "." + std::to_string(std::random_device{}()) + ".partial";
    bool written = false;
    {
        std::ofstream out(partial, std::ios::binary);
        const TextureCacheHeader h{{'D', 'L', 'T', '3'}, TEXTURE_CACHE_FORMAT, uint32_t(t.texels.size()),
                                   uint32_t(t.blockIndices.size()), uint32_t(t.palette.size()),
                                   t.colour0Transparent ? 1u : 0u};
        out.write(reinterpret_cast<const char *>(&h), sizeof h);
        out.write(reinterpret_cast<const char *>(t.texels.data()), std::streamsize(t.texels.size()));
        out.write(reinterpret_cast<const char *>(t.blockIndices.data()), std::streamsize(t.blockIndices.size() * 2));
        out.write(reinterpret_cast<const char *>(t.palette.data()), std::streamsize(t.palette.size() * 2));
        out.close();
        written = bool(out);
    }
    std::error_code failed;
    if (written)
        std::filesystem::rename(partial, path, failed);
    if (!written || failed) // no entry: the next run converts again
        std::filesystem::remove(partial, ignored);
}

// Step 5: ptexconv reduces the colours or encodes Compressed4x4, all frames as one tall image.
bool packWithPtexconv(const std::vector<std::vector<Rgba>> &frames, bool anyHidden, const std::string &path,
                      BakedTexture3D &out, std::vector<std::string> &errors)
{
    const TexelFormat f = out.format;
    const int stackedHeight = out.height * int(frames.size());
    if (stackedHeight > TEXTURE_SIDE_MAX)
    {
        errors.push_back(path + ": error: " + std::to_string(frames.size()) + " frames of " +
                         std::to_string(out.height) + " texels are more than 1024 texels high; the colour " +
                         "reduction and " + texelFormatName(TexelFormat::Compressed4x4) +
                         " work on all frames at once: use fewer frames or fewer colours");
        return false;
    }
    std::vector<COLOR32> px;
    px.reserve(size_t(out.width) * size_t(stackedHeight));
    for (const std::vector<Rgba> &frame : frames)
        for (Rgba c : frame)
        {
            // Formats without per-texel alpha see on/off alpha, decided here as for the exact path.
            const uint32_t a = hasTexelAlpha(f) ? c.a : visible(c, f) ? 255u : 0u;
            px.push_back(uint32_t(c.r) | uint32_t(c.g) << 8 | uint32_t(c.b) << 16 | a << 24);
        }

    TEXTURE texture{};
    static char paletteName[] = "pal";
    TxConversionParameters params{};
    params.px = px.data();
    params.width = unsigned(out.width);
    params.height = unsigned(stackedHeight);
    params.fmt = int(f);
    params.c0xp = hasTransparentColour0(f) && anyHidden;
    params.colorEntries = unsigned(f == TexelFormat::Compressed4x4 ? compressed4x4Colours(out.width, stackedHeight)
                                                                   : maxPaletteColours(f));
    params.threshold = 0; // Compressed4x4: no merging of similar palettes (best quality)
    params.balance.balance = RX_BALANCE_DEFAULT;
    params.balance.colorBalance = RX_COLORBALANCE_DEFAULT;
    params.balance.enhanceColors = RX_FALSE;
    params.dest = &texture;
    params.pnam = paletteName;

    const size_t texelCount = size_t(out.texelBytesPerFrame()) * frames.size();
    const size_t indexCount =
        f == TexelFormat::Compressed4x4 ? size_t(out.blockIndexBytesPerFrame() / 2) * frames.size() : 0;
    const bool cached = !texture3DCacheFolder().empty();
    const uint64_t key = cached ? textureCacheKey(params, px) : 0;
    if (cached && loadCachedTexture(key, texelCount, indexCount, out))
        return true;

    const TxConversionResult result = TxConvert(&params);

    const bool ok = result == TEXCONV_SUCCESS && texture.texels.texel;
    if (ok)
    {
        out.texels.assign(texture.texels.texel, texture.texels.texel + texelCount);
        if (f == TexelFormat::Compressed4x4)
            out.blockIndices.assign(texture.texels.cmp, texture.texels.cmp + indexCount);
        out.palette.assign(texture.palette.pal, texture.palette.pal + texture.palette.nColors);
        out.colour0Transparent = params.c0xp != 0;
        if (cached)
            storeCachedTexture(key, out);
    }
    else
        errors.push_back(path + ": error: the texture converter (ptexconv) failed: " +
                         (result == TEXCONV_NOMEM ? "out of memory" : "invalid parameters"));
    std::free(texture.texels.texel);
    std::free(texture.texels.cmp);
    std::free(texture.texels.name);
    std::free(texture.palette.pal);
    std::free(texture.palette.name);
    return ok;
}
} // namespace

void setTexture3DCacheFolder(const std::string &folder) { texture3DCacheFolder() = folder; }

bool bakeTexture3D(const ArtImage &image, std::optional<TexelFormat> format, const std::string &path,
                   BakedTexture3D &out, std::vector<std::string> &errors, std::vector<std::string> &warnings)
{
    out = BakedTexture3D{};
    if (image.frames.empty())
    {
        errors.push_back(path + ": error: the image has no frames");
        return false;
    }
    // 1. Size.
    out.artWidth = image.width;
    out.artHeight = image.height;
    out.width = textureSideFor(image.width);
    out.height = textureSideFor(image.height);
    out.frameCount = int(image.frames.size());
    if (out.width == 0 || out.height == 0)
    {
        errors.push_back(path + ": error: " + std::to_string(image.width) + "x" + std::to_string(image.height) +
                         " is larger than a 3D texture can be (1024 texels a side)");
        return false;
    }
    if (out.width != image.width || out.height != image.height)
        warnings.push_back(path + ": warning: " + std::to_string(image.width) + "x" + std::to_string(image.height) +
                           " is stored as " + std::to_string(out.width) + "x" + std::to_string(out.height) +
                           " (3D textures are powers of two): the padding is transparent, so a repeating "
                           "texture shows it; make the image a power of two to repeat it");
    const std::vector<std::vector<Rgba>> frames = padFrames(image, out.width, out.height);

    // 2-3. Alpha levels, the format.
    for (const std::vector<Rgba> &frame : frames)
        for (Rgba c : frame)
            out.translucentTexels += alpha5(c.a) > 0 && alpha5(c.a) < 31;
    out.format = format ? *format : automaticFormat(frames, out.translucentTexels);
    if (out.translucentTexels > 0 && !hasTexelAlpha(out.format))
        warnings.push_back(path + ": warning: " + std::to_string(out.translucentTexels) + " translucent texels: " +
                           texelFormatName(out.format) + " has no per-texel transparency, so they became " +
                           "transparent (alpha < 50%) or opaque (A3I5 and A5I3 keep it)");

    // 4-5. Pack.
    bool anyHidden = false;
    const std::vector<uint16_t> palette = colours(frames, out.format, anyHidden);
    out.sourceColours = int(palette.size());
    const int room = maxPaletteColours(out.format) - (hasTransparentColour0(out.format) && anyHidden ? 1 : 0);
    if (out.format == TexelFormat::Direct ||
        (out.format != TexelFormat::Compressed4x4 && int(palette.size()) <= room))
    {
        packExact(frames, palette, anyHidden, out);
        return true;
    }
    if (out.format != TexelFormat::Compressed4x4)
        out.reducedFrom = int(palette.size());
    return packWithPtexconv(frames, anyHidden, path, out, errors);
}

bool bakeDepthMap(const ArtImage &image, const std::string &path, BakedTexture3D &out,
                  std::vector<std::string> &errors)
{
    out = BakedTexture3D{};
    if (image.frames.size() != 1)
    {
        errors.push_back(path + ": error: a depth map has one frame (it has " + std::to_string(image.frames.size()) +
                         ")");
        return false;
    }
    out.format = TexelFormat::Palette256;
    out.artWidth = image.width;
    out.artHeight = image.height;
    out.width = textureSideFor(image.width);
    out.height = textureSideFor(image.height);
    out.frameCount = 1;
    if (out.width == 0 || out.height == 0)
    {
        errors.push_back(path + ": error: " + std::to_string(image.width) + "x" + std::to_string(image.height) +
                         " is larger than a 3D texture can be (1024 texels a side)");
        return false;
    }
    out.texels.assign(size_t(out.width) * size_t(out.height), 255); // the padding: far
    for (int y = 0; y < image.height; y++)
        for (int x = 0; x < image.width; x++)
        {
            const Rgba c = image.frames[0][size_t(y) * size_t(image.width) + size_t(x)];
            out.texels[size_t(y) * size_t(out.width) + size_t(x)] = uint8_t((c.r + c.g + c.b + 1) / 3);
        }
    for (int g = 0; g < 256; g++)
        out.palette.push_back(uint16_t((g >> 3) * 0x421)); // rgb15 grey: the same 5 bits in each channel
    out.sourceColours = 256;
    return true;
}

// --- Decoding (GBATEK "DS 3D Texture Formats") ----------------------------------------------------

namespace
{
Rgba fromRgb15(uint16_t c, uint8_t a = 255)
{
    const auto expand = [](int v) { return uint8_t(v << 3 | v >> 2); };
    return Rgba{expand(c & 31), expand(c >> 5 & 31), expand(c >> 10 & 31), a};
}

uint16_t mix(uint16_t c0, uint16_t c1, int w0, int w1, int total)
{
    uint16_t out = 0;
    for (int shift = 0; shift < 15; shift += 5)
        out |= uint16_t((((c0 >> shift & 31) * w0 + (c1 >> shift & 31) * w1) / total) << shift);
    return out;
}
} // namespace

Texture3DData BakedTexture3D::data() const
{
    return Texture3DData{format,
                         uint16_t(width),
                         uint16_t(height),
                         uint16_t(artWidth),
                         uint16_t(artHeight),
                         colour0Transparent,
                         uint16_t(palette.size()),
                         palette.empty() ? nullptr : palette.data(),
                         texels.data(),
                         blockIndices.empty() ? nullptr : blockIndices.data()};
}

std::vector<Rgba> decodeTexture3D(const Texture3DData &t, int frame)
{
    const int w = t.width, h = t.height;
    std::vector<Rgba> out(size_t(w) * size_t(h));
    const uint8_t *texels = t.texels + size_t(frame) * size_t(t.texelBytesPerFrame());
    const auto paletteColour = [&](size_t i) { return i < t.paletteColours ? t.palette[i] : uint16_t(0); };

    if (t.format == TexelFormat::Compressed4x4)
    {
        const uint16_t *indices = t.blockIndices + size_t(frame) * size_t(t.blockIndexBytesPerFrame() / 2);
        const int blocksWide = w / 4;
        for (int by = 0; by < h / 4; by++)
            for (int bx = 0; bx < blocksWide; bx++)
            {
                const int block = by * blocksWide + bx;
                const uint16_t entry = indices[block];
                const size_t base = size_t(entry & 0x3FFF) * 2; // in colours (the index counts 4-byte steps)
                const int mode = entry >> 14;
                const uint16_t c0 = paletteColour(base), c1 = paletteColour(base + 1);
                for (int y = 0; y < 4; y++)
                    for (int x = 0; x < 4; x++)
                    {
                        const int code = texels[block * 4 + y] >> (x * 2) & 3;
                        Rgba c{};
                        if (code < 2)
                            c = fromRgb15(code ? c1 : c0);
                        else if (code == 2)
                            c = fromRgb15(mode == 1   ? mix(c0, c1, 1, 1, 2)
                                          : mode == 3 ? mix(c0, c1, 5, 3, 8)
                                                      : paletteColour(base + 2));
                        else if (mode == 2)
                            c = fromRgb15(paletteColour(base + 3));
                        else if (mode == 3)
                            c = fromRgb15(mix(c0, c1, 3, 5, 8));
                        // else (modes 0, 1): transparent
                        out[size_t(by * 4 + y) * size_t(w) + size_t(bx * 4 + x)] = c;
                    }
            }
        return out;
    }

    const int bits = texelBits(t.format);
    for (int i = 0; i < w * h; i++)
    {
        Rgba &c = out[size_t(i)];
        switch (t.format)
        {
        case TexelFormat::Direct:
        {
            const uint16_t v = uint16_t(texels[i * 2] | texels[i * 2 + 1] << 8);
            c = v & 0x8000 ? fromRgb15(v & 0x7FFF) : Rgba{};
            break;
        }
        case TexelFormat::A3I5:
        {
            const int a3 = texels[i] >> 5;
            const int a5 = a3 * 4 + a3 / 2; // the hardware's 3-bit to 5-bit expansion
            c = a5 ? fromRgb15(paletteColour(texels[i] & 31), uint8_t(a5 * 255 / 31)) : Rgba{};
            break;
        }
        case TexelFormat::A5I3:
        {
            const int a5 = texels[i] >> 3;
            c = a5 ? fromRgb15(paletteColour(texels[i] & 7), uint8_t(a5 * 255 / 31)) : Rgba{};
            break;
        }
        default:
        {
            const int v = texels[i * bits / 8] >> (i * bits % 8) & ((1 << bits) - 1);
            c = v == 0 && t.colour0Transparent ? Rgba{} : fromRgb15(paletteColour(size_t(v)));
            break;
        }
        }
    }
    return out;
}
