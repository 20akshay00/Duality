#include "duality/asset_pipeline/art/art_converter.h"

#include "duality/asset_pipeline/art/art_import_settings.h"
#include "duality/core/memory/engine_limits.h" // DL_MARKUP_COLORS_DEFAULT

#include "third_party/cute_aseprite/cute_aseprite.h"
#include "third_party/lodepng/lodepng.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <stdexcept>

namespace fs = std::filesystem;

namespace {
int markupColorCount = DL_MARKUP_COLORS_DEFAULT; // setMarkupColors
} // namespace

void setMarkupColors(int markupColors) { markupColorCount = markupColors; }
int bitmapColorLimit() { return 224 - 15 * markupColorCount; }

namespace {

// --- Flattening Aseprite layers ----------------------------------------------------------

// One pixel of a cel, as RGBA, whatever the file's colour mode.
Rgba celPixel(const ase_t &ase, const ase_cel_t &cel, int index)
{
    const uint8_t *p = static_cast<const uint8_t *>(cel.pixels);
    switch (ase.mode)
    {
    case ASE_MODE_RGBA:
        return {p[index * 4], p[index * 4 + 1], p[index * 4 + 2], p[index * 4 + 3]};
    case ASE_MODE_GRAYSCALE:
        return {p[index * 2], p[index * 2], p[index * 2], p[index * 2 + 1]};
    case ASE_MODE_INDEXED:
    default: {
        const int i = p[index];
        if (i == ase.transparent_palette_entry_index || i >= ase.palette.entry_count)
            return {};
        const ase_color_t c = ase.palette.entries[i].color;
        return {c.r, c.g, c.b, c.a};
    }
    }
}

// Normal blending: src over dst, with src's alpha scaled by `opacity` (0-255).
Rgba blend(Rgba src, Rgba dst, int opacity)
{
    const int sa = src.a * opacity / 255;
    if (sa == 0)
        return dst;
    if (sa == 255 || dst.a == 0)
        return {src.r, src.g, src.b, uint8_t(sa)};
    const int da = dst.a * (255 - sa) / 255; // what shows through
    const int a = sa + da;
    auto mix = [&](int s, int d) { return uint8_t((s * sa + d * da + a / 2) / a); };
    return {mix(src.r, dst.r), mix(src.g, dst.g), mix(src.b, dst.b), uint8_t(a)};
}

const ase_layer_t *topLevel(const ase_layer_t *layer)
{
    while (layer->parent)
        layer = layer->parent;
    return layer;
}

bool isReference(const ase_layer_t *layer)
{
    for (; layer; layer = layer->parent)
        if (layer->flags & ASE_LAYER_FLAGS_REFERENCE)
            return true;
    return false;
}

// Visible, counting every parent up to (not including) `stop`.
bool visibleBelow(const ase_layer_t *layer, const ase_layer_t *stop)
{
    for (; layer && layer != stop; layer = layer->parent)
        if (!(layer->flags & ASE_LAYER_FLAGS_VISIBLE))
            return false;
    return true;
}

// The cel a (possibly linked) cel shows: linked cels point at the same layer's cel in another frame.
const ase_cel_t *resolve(const ase_t &ase, const ase_cel_t *cel)
{
    for (int guard = 0; cel && cel->is_linked && guard < ase.frame_count; guard++)
    {
        const ase_frame_t &f = ase.frames[cel->linked_frame_index];
        const ase_cel_t *next = nullptr;
        for (int k = 0; k < f.cel_count; k++)
            if (f.cels[k].layer == cel->layer)
                next = &f.cels[k];
        cel = next;
    }
    return cel && !cel->is_linked ? cel : nullptr;
}

// Frame `f` flattened, with only the layers `include` accepts, in layer order (bottom first).
template <class Include>
std::vector<Rgba> flatten(const ase_t &ase, int f, Include include)
{
    std::vector<Rgba> out(size_t(ase.w * ase.h));
    const ase_frame_t &frame = ase.frames[f];
    std::vector<const ase_cel_t *> cels;
    for (int c = 0; c < frame.cel_count; c++)
        if (!isReference(frame.cels[c].layer) && include(frame.cels[c].layer))
            cels.push_back(&frame.cels[c]);
    std::stable_sort(cels.begin(), cels.end(), [](const ase_cel_t *a, const ase_cel_t *b) { return a->layer < b->layer; });

    for (const ase_cel_t *original : cels)
    {
        const ase_cel_t *cel = resolve(ase, original);
        if (!cel || !cel->pixels)
            continue; // a tilemap cel, or a broken link: nothing to draw
        const int opacity = int(original->opacity * original->layer->opacity * 255.0f + 0.5f);
        for (int y = 0; y < cel->h; y++)
            for (int x = 0; x < cel->w; x++)
            {
                const int X = original->x + x, Y = original->y + y;
                if (X < 0 || Y < 0 || X >= ase.w || Y >= ase.h)
                    continue;
                Rgba &dst = out[size_t(Y * ase.w + X)];
                dst = blend(celPixel(ase, *cel, y * cel->w + x), dst, opacity);
            }
    }
    return out;
}

bool hasCels(const ase_t &ase, int f, const ase_layer_t *top)
{
    const ase_frame_t &frame = ase.frames[f];
    for (int c = 0; c < frame.cel_count; c++)
        if (topLevel(frame.cels[c].layer) == top && !isReference(frame.cels[c].layer))
            return true;
    return false;
}

// The animations and frames of a parsed file (art_converter.h, "Reading").
void readFrames(const ase_t &ase, ArtImage &out)
{
    out.width = ase.w;
    out.height = ase.h;
    auto visible = [](const ase_layer_t *layer) { return visibleBelow(layer, nullptr); };

    // Top-level layers that have cels somewhere (reference layers don't count).
    std::vector<const ase_layer_t *> tops;
    for (int l = 0; l < ase.layer_count; l++)
    {
        const ase_layer_t *layer = &ase.layers[l];
        if (layer->parent || isReference(layer))
            continue;
        for (int f = 0; f < ase.frame_count; f++)
            if (hasCels(ase, f, layer))
            {
                tops.push_back(layer);
                break;
            }
    }

    if (ase.tag_count == 0 && ase.frame_count > 1 && tops.size() > 1)
    {
        // One animation per top-level layer: its frames, from its first cel to its last.
        for (const ase_layer_t *top : tops)
        {
            int first = -1, last = -1;
            for (int f = 0; f < ase.frame_count; f++)
                if (hasCels(ase, f, top))
                {
                    first = first < 0 ? f : first;
                    last = f;
                }
            ArtAnimation anim;
            anim.name = top->name ? top->name : "";
            anim.first = int(out.frames.size());
            anim.count = last - first + 1;
            for (int f = first; f <= last; f++)
            {
                out.frames.push_back(flatten(ase, f, [&](const ase_layer_t *layer) {
                    return topLevel(layer) == top && visibleBelow(layer, top);
                }));
                out.durationsMs.push_back(ase.frames[f].duration_milliseconds);
            }
            out.animations.push_back(anim);
        }
        return;
    }

    for (int f = 0; f < ase.frame_count; f++)
    {
        out.frames.push_back(flatten(ase, f, visible));
        out.durationsMs.push_back(ase.frames[f].duration_milliseconds);
    }
    if (ase.tag_count > 0)
        for (int t = 0; t < ase.tag_count; t++)
        {
            const ase_tag_t &tag = ase.tags[t];
            ArtAnimation anim;
            anim.name = tag.name ? tag.name : "";
            anim.first = tag.from_frame;
            anim.count = tag.to_frame - tag.from_frame + 1;
            anim.direction = tag.loop_animation_direction == ASE_ANIMATION_DIRECTION_BACKWORDS ? AnimationDirection::Reverse
                             : tag.loop_animation_direction == ASE_ANIMATION_DIRECTION_PINGPONG ? AnimationDirection::PingPong
                                                                                               : AnimationDirection::Forward;
            out.animations.push_back(anim);
        }
    else if (ase.frame_count > 1)
        out.animations.push_back({"default", 0, ase.frame_count, AnimationDirection::Forward});
}

// --- Baking ------------------------------------------------------------------------------

struct ImageSize
{
    int w, h;
};

// Legal hardware sprite sizes (texture.h).
constexpr ImageSize SPRITE_SIZES[] = {{8, 8},  {16, 16}, {32, 32}, {64, 64}, {16, 8},  {32, 8},
                                 {32, 16}, {64, 32}, {8, 16},  {8, 32},  {16, 32}, {32, 64}};

// Text as the inside of a C string literal: quotes and backslashes escaped.
std::string cString(const std::string &text)
{
    std::string out;
    for (char c : text)
        out += c == '"' || c == '\\' ? std::string("\\") + c : std::string(1, c);
    return out;
}

// Background textures (bakeArt, steps 3-4 for images larger than a sprite).
constexpr int MAX_IMAGE_TILES = IMAGE_TILES - 1; // tile 0 of the pool stays blank

using CellPixels = std::array<uint8_t, 64>; // an 8x8 cell's palette indices, row by row

CellPixels flipped(const CellPixels &c, bool x, bool y)
{
    CellPixels out;
    for (int j = 0; j < 8; j++)
        for (int i = 0; i < 8; i++)
            out[size_t(j * 8 + i)] = c[size_t((y ? 7 - j : j) * 8 + (x ? 7 - i : i))];
    return out;
}

bool bakeBackground(const ArtImage &image, const std::vector<int> &colourOf, const std::string &path, BakedArt &out,
                    std::vector<std::string> &errors, std::vector<std::string> &warnings)
{
    out.background = true;
    out.format = SpriteFormat::Bpp8;
    out.width = image.width;
    out.height = image.height;
    if (out.palette.size() > 255)
    {
        errors.push_back(path + ": error: " + std::to_string(out.palette.size()) +
                         " colours (after rounding to the DS's 15-bit colours); a background can have at most 255");
        return false;
    }
    if (image.frames.size() > 1)
        warnings.push_back(path + ": warning: " + std::to_string(image.frames.size()) +
                           " frames; a background (larger than 64x64) shows only the first");
    out.frameCount = 1;
    out.frameTicks = {1};
    out.animations.clear();

    std::map<uint16_t, uint8_t> index; // rgb15 -> palette index (1..)
    for (size_t i = 0; i < out.palette.size(); i++)
        index[out.palette[i]] = uint8_t(i + 1);

    // Each cell: blank, a tile seen before (maybe flipped), or a new tile.
    std::map<CellPixels, int> seen; // tile -> its number (1-based)
    out.map.assign(size_t(out.cellsWide()) * size_t(out.cellsHigh()), 0);
    for (int cy = 0; cy < out.cellsHigh(); cy++)
        for (int cx = 0; cx < out.cellsWide(); cx++)
        {
            CellPixels cell{};
            bool blank = true;
            for (int j = 0; j < 8; j++)
                for (int i = 0; i < 8; i++)
                {
                    const int x = cx * 8 + i, y = cy * 8 + j;
                    if (x >= image.width || y >= image.height)
                        continue; // padding: transparent
                    const int c = colourOf[size_t(y * image.width + x)]; // the first frame
                    if (c < 0)
                        continue;
                    cell[size_t(j * 8 + i)] = index[uint16_t(c)];
                    blank = false;
                }
            if (blank)
                continue; // entry 0: the pool's blank tile

            uint16_t entry = 0;
            for (int f = 0; f < 4 && !entry; f++) // as it is, flipped in x, in y, in both
            {
                const bool fx = f & 1, fy = f & 2;
                auto it = seen.find(flipped(cell, fx, fy));
                if (it != seen.end()) // this cell is that tile, shown flipped the same way
                    entry = uint16_t(it->second | (fx ? 1 << 10 : 0) | (fy ? 1 << 11 : 0));
            }
            if (!entry)
            {
                const int number = int(seen.size()) + 1;
                seen[cell] = number;
                out.tiles.insert(out.tiles.end(), cell.begin(), cell.end());
                entry = uint16_t(number);
            }
            out.map[size_t(cy * out.cellsWide() + cx)] = entry;
        }
    out.tileCount = int(seen.size());
    if (out.tileCount == 0)
    {
        errors.push_back(path + ": error: the image is fully transparent");
        return false;
    }
    if (out.tileCount > MAX_IMAGE_TILES)
    {
        // Too many tiles for a tiled layer: a bitmap (a Bitmap layer's: the screen plan), if it fits one.
        if (image.width > 256 || image.height > 256 || int(out.palette.size()) > bitmapColorLimit())
        {
            errors.push_back(path + ": error: " + std::to_string(out.tileCount) + " distinct 8x8 tiles; a tiled " +
                             "background can have at most " + std::to_string(MAX_IMAGE_TILES) +
                             " (the screen's tile pool), counting flipped repeats once; as a bitmap it would need " +
                             "at most 256x256 pixels and " + std::to_string(bitmapColorLimit()) + " colours (224, less 15 " +
                             "for each of the " + std::to_string(markupColorCount) + " markup colours in Engine limits) (it has " +
                             std::to_string(image.width) + "x" +
                             std::to_string(image.height) + ", " + std::to_string(out.palette.size()) + ")");
            return false;
        }
        out.bitmap = true;
        out.tileCount = 0;
        out.map.clear();
        out.tiles.assign(size_t(image.width) * size_t(image.height), 0);
        for (int y = 0; y < image.height; y++)
            for (int x = 0; x < image.width; x++)
            {
                const int c = colourOf[size_t(y * image.width + x)];
                if (c >= 0)
                    out.tiles[size_t(y * image.width + x)] = index[uint16_t(c)];
            }
        warnings.push_back(path + ": note: " + std::to_string(image.width) + "x" + std::to_string(image.height) +
                           " has too many distinct tiles for a tiled layer: a bitmap, for a Bitmap layer (the screen plan)");
    }
    return true;
}

std::string hex(int value, int digits)
{
    char buf[16];
    std::snprintf(buf, sizeof buf, "0x%0*X", digits, value);
    return buf;
}

// A texture's 3D form as constants: dlArt3DTexelsN, its block indices and palette, dlArt3DN.
void writeTexture3D(std::ostringstream &o, const BakedTexture3D &t, const std::string &id)
{
    o << "// 3D: " << texelFormatName(t.format) << ", " << t.width << "x" << t.height << ", "
      << t.palette.size() << " palette colours";
    if (t.reducedFrom > 0)
        o << " (reduced from " << t.reducedFrom << ")";
    o << "\n";
    o << "alignas(4) static const uint8_t dlArt3DTexels" << id << "[] = {";
    for (size_t k = 0; k < t.texels.size(); k++)
        o << (k % 16 == 0 ? "\n    " : " ") << hex(t.texels[k], 2) << ",";
    o << "\n};\n";
    if (!t.blockIndices.empty())
    {
        o << "alignas(4) static const uint16_t dlArt3DIndices" << id << "[] = {";
        for (size_t k = 0; k < t.blockIndices.size(); k++)
            o << (k % 12 == 0 ? "\n    " : " ") << hex(t.blockIndices[k], 4) << ",";
        o << "\n};\n";
    }
    if (!t.palette.empty())
    {
        o << "alignas(4) static const uint16_t dlArt3DPalette" << id << "[] = {";
        for (size_t k = 0; k < t.palette.size(); k++)
            o << (k % 12 == 0 ? "\n    " : " ") << hex(t.palette[k], 4) << ",";
        o << "\n};\n";
    }
    o << "static const Texture3DData dlArt3D" << id << " = {TexelFormat::" << texelFormatName(t.format) << ", "
      << t.width << ", " << t.height << ", " << t.artWidth << ", " << t.artHeight << ", "
      << (t.colour0Transparent ? "true" : "false") << ", " << t.palette.size() << ", "
      << (t.palette.empty() ? std::string("nullptr") : "dlArt3DPalette" + id) << ", dlArt3DTexels" << id << ", "
      << (t.blockIndices.empty() ? std::string("nullptr") : "dlArt3DIndices" + id) << "};\n";
}

} // namespace

// --- Reading ---------------------------------------------------------------------------------

bool readAsepriteMemory(const void *data, int size, const std::string &path, ArtImage &out,
                        std::vector<std::string> &errors)
{
    ase_t *ase = nullptr;
    try
    {
        // cute_aseprite's assertions and warnings throw (art_libraries.cpp).
        ase = cute_aseprite_load_from_memory(data, size, nullptr);
        if (!ase)
        {
            errors.push_back(path + ": error: not a readable Aseprite file");
            return false;
        }
        for (int l = 0; l < ase->layer_count; l++)
            if (ase->layers[l].type != ASE_LAYER_TYPE_NORMAL && ase->layers[l].type != ASE_LAYER_TYPE_GROUP)
            {
                errors.push_back(path + ": error: layer '" + std::string(ase->layers[l].name ? ase->layers[l].name : "") +
                                 "' is a tilemap layer; tilemaps aren't supported yet");
                cute_aseprite_free(ase);
                return false;
            }
        out = ArtImage{};
        readFrames(*ase, out);
        cute_aseprite_free(ase);
        return true;
    }
    catch (const std::exception &e)
    {
        // The reader stopped half way (memory isn't freed: this is a build tool, and it's about to stop).
        errors.push_back(path + ": error: the Aseprite reader can't read this file (" + e.what() +
                         "); files using Aseprite 1.3 tilesets aren't supported");
        return false;
    }
}

bool readAseprite(const std::string &path, ArtImage &out, std::vector<std::string> &errors)
{
    std::ifstream in(path, std::ios::binary);
    if (!in)
    {
        errors.push_back(path + ": error: can't open the file");
        return false;
    }
    std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    return readAsepriteMemory(bytes.data(), int(bytes.size()), path, out, errors);
}

bool readPng(const std::string &path, ArtImage &out, std::vector<std::string> &errors)
{
    std::vector<unsigned char> pixels;
    unsigned w = 0, h = 0;
    const unsigned error = lodepng::decode(pixels, w, h, path); // any PNG -> RGBA, 8 bits per channel
    if (error)
    {
        errors.push_back(path + ": error: can't read the PNG (" + lodepng_error_text(error) + ")");
        return false;
    }
    out = ArtImage{};
    out.width = int(w);
    out.height = int(h);
    std::vector<Rgba> frame(size_t(w) * h);
    for (size_t i = 0; i < frame.size(); i++)
        frame[i] = {pixels[i * 4], pixels[i * 4 + 1], pixels[i * 4 + 2], pixels[i * 4 + 3]};
    out.frames.push_back(std::move(frame));
    out.durationsMs.push_back(100);
    return true;
}

// --- Baking ------------------------------------------------------------------------------------

uint16_t toRgb15(Rgba c)
{
    auto five = [](int v) { return (v * 31 + 127) / 255; };
    return uint16_t(five(c.r) | (five(c.g) << 5) | (five(c.b) << 10));
}

namespace
{
// Frame durations in frames at 60 per second (at most 65535, about 18 minutes), and the
// animations checked against the frames.
bool bakeFrameTicks(const ArtImage &image, const std::string &path, BakedArt &out, std::vector<std::string> &errors)
{
    for (int ms : image.durationsMs)
        out.frameTicks.push_back(std::clamp((ms * 60 + 500) / 1000, 1, 65535));
    for (const ArtAnimation &anim : image.animations)
        if (anim.count <= 0 || anim.first < 0 || anim.first + anim.count > out.frameCount)
        {
            errors.push_back(path + ": error: animation '" + anim.name + "' has frames outside the file");
            return false;
        }
    return true;
}
} // namespace

namespace {

// Steps 1-2 of a bake: alpha to on/off, colours to rgb15 (colourOf: per pixel of all frames, -1
// transparent), and the sorted palette into out.palette.
void bakePalette(const ArtImage &image, const std::string &path, BakedArt &out, std::vector<int> &colourOf,
                 std::vector<std::string> &warnings)
{
    colourOf.reserve(image.frames.size() * image.frames[0].size());
    std::vector<uint16_t> palette;
    for (const std::vector<Rgba> &frame : image.frames)
        for (Rgba c : frame)
        {
            if (c.a != 0 && c.a != 255)
                out.partialAlphaPixels++;
            if (c.a < 128)
            {
                colourOf.push_back(-1);
                continue;
            }
            const uint16_t rgb = toRgb15(c);
            colourOf.push_back(rgb);
            palette.push_back(rgb);
        }
    std::sort(palette.begin(), palette.end());
    palette.erase(std::unique(palette.begin(), palette.end()), palette.end());
    out.palette = palette;
    if (out.partialAlphaPixels > 0)
        warnings.push_back(path + ": warning: " + std::to_string(out.partialAlphaPixels) +
                           " semi-transparent pixels: sprites have no per-pixel transparency, so they became "
                           "transparent (alpha < 50%) or opaque");
}

} // namespace

bool bakeArt(const ArtImage &image, const std::string &name, const std::string &path, BakedArt &out,
             std::vector<std::string> &errors, std::vector<std::string> &warnings, bool asBackground)
{
    out = BakedArt{};
    out.name = name;
    out.artWidth = image.width;
    out.artHeight = image.height;
    out.frameCount = int(image.frames.size());
    out.animations = image.animations;
    if (image.frames.empty())
    {
        errors.push_back(path + ": error: the image has no frames");
        return false;
    }

    // 1-2. Alpha to on/off, colours to rgb15, the palette.
    std::vector<int> colourOf; // per pixel of all frames: rgb15, or -1 for transparent
    bakePalette(image, path, out, colourOf, warnings);
    const std::vector<uint16_t> &palette = out.palette;

    if (asBackground || image.width > 64 || image.height > 64)
        return bakeBackground(image, colourOf, path, out, errors, warnings);

    // 3. The format.
    if (palette.size() > 255)
    {
        errors.push_back(path + ": error: " + std::to_string(palette.size()) +
                         " colours (after rounding to the DS's 15-bit colours); a sprite can have at most 255");
        return false;
    }
    out.format = palette.size() <= 15 ? SpriteFormat::Bpp4 : SpriteFormat::Bpp8;

    // 4. The hardware size: the smallest legal size that holds the image.
    const ImageSize *best = nullptr;
    for (const ImageSize &s : SPRITE_SIZES)
        if (s.w >= image.width && s.h >= image.height && (!best || s.w * s.h < best->w * best->h))
            best = &s;
    if (!best)
    {
        errors.push_back(path + ": error: " + std::to_string(image.width) + "x" + std::to_string(image.height) +
                         " has no hardware sprite size (64x64 at most; 64 wide or high only as 64x32 / 32x64)");
        return false;
    }
    out.width = best->w;
    out.height = best->h;
    out.offsetX = (out.width - image.width) / 2;
    out.offsetY = (out.height - image.height) / 2;

    // 5. Tiles, frame by frame.
    std::map<uint16_t, int> index; // rgb15 -> palette index (1..)
    for (size_t i = 0; i < palette.size(); i++)
        index[palette[i]] = int(i) + 1;
    const int frameBytes = out.bytesPerFrame();
    const int tilesPerRow = out.width / 8;
    out.tiles.assign(size_t(frameBytes) * image.frames.size(), 0);
    const size_t pixelsPerFrame = size_t(image.width) * size_t(image.height);
    for (size_t f = 0; f < image.frames.size(); f++)
    {
        uint8_t *dst = out.tiles.data() + f * size_t(frameBytes);
        for (int y = 0; y < image.height; y++)
            for (int x = 0; x < image.width; x++)
            {
                const int c = colourOf[f * pixelsPerFrame + size_t(y * image.width + x)];
                if (c < 0)
                    continue;
                const int v = index[uint16_t(c)];
                const int sx = x + out.offsetX, sy = y + out.offsetY;
                const int tile = (sy / 8) * tilesPerRow + sx / 8;
                const int inTile = (sy % 8) * 8 + sx % 8;
                if (out.format == SpriteFormat::Bpp8)
                    dst[tile * 64 + inTile] = uint8_t(v);
                else
                    dst[tile * 32 + inTile / 2] |= uint8_t(inTile % 2 ? v << 4 : v); // left pixel: low nibble
            }
    }

    // 6. Durations in frames.
    return bakeFrameTicks(image, path, out, errors);
}

bool bakeNinePatch(const ArtImage &image, const std::array<int, 4> &margins, const std::string &name,
                   const std::string &path, BakedArt &out, std::vector<std::string> &errors,
                   std::vector<std::string> &warnings)
{
    out = BakedArt{};
    out.name = name;
    out.width = out.artWidth = image.width;
    out.height = out.artHeight = image.height;
    const int l = margins[0], t = margins[1], r = margins[2], b = margins[3];
    if (image.frames.size() != 1)
    {
        errors.push_back(path + ": error: a nine-patch (ninePatch) is one image, not " +
                         std::to_string(image.frames.size()) + " frames");
        return false;
    }
    const int centreW = image.width - l - r, centreH = image.height - t - b;
    if (centreW < 1 || centreH < 1)
    {
        errors.push_back(path + ": error: the nine-patch margins (" + std::to_string(l + r) + " across, " +
                         std::to_string(t + b) + " down) leave no centre in a " + std::to_string(image.width) +
                         "x" + std::to_string(image.height) + " image");
        return false;
    }
    std::vector<int> colourOf;
    bakePalette(image, path, out, colourOf, warnings);
    if (out.palette.size() > 255)
    {
        errors.push_back(path + ": error: " + std::to_string(out.palette.size()) +
                         " colours (after rounding to the DS's 15-bit colours); a sprite can have at most 255");
        return false;
    }
    out.format = out.palette.size() <= 15 ? SpriteFormat::Bpp4 : SpriteFormat::Bpp8;
    std::map<uint16_t, int> index; // rgb15 -> palette index (1..)
    for (size_t i = 0; i < out.palette.size(); i++)
        index[out.palette[i]] = int(i) + 1;

    // Where a piece's pixel comes from: corners as they are; edges and the centre repeat their part
    // of the image from its start.
    auto source = [&](int piece, int px, int py, int &sx, int &sy) {
        const int farX = image.width - r, farY = image.height - b;
        if (piece < 4)
        {
            sx = piece % 2 == 0 ? px : farX + px;
            sy = piece < 2 ? py : farY + py;
            return;
        }
        const int alongX = l + px % centreW, alongY = t + py % centreH;
        switch (NinePatchStrip((piece - 4) / 4))
        {
        case NinePatchStrip::Top: sx = alongX, sy = py; break;
        case NinePatchStrip::Bottom: sx = alongX, sy = farY + py; break;
        case NinePatchStrip::Left: sx = px, sy = alongY; break;
        case NinePatchStrip::Right: sx = farX + px, sy = alongY; break;
        default: sx = alongX, sy = alongY; break; // the centre rows
        }
    };

    NinePatchData patch{uint8_t(l), uint8_t(t), uint8_t(r), uint8_t(b), 0, {}};
    int block = 0;
    for (int piece = 0; piece < NINE_PATCH_PIECES; piece++)
    {
        int w, h;
        nine_patch::pieceSize(piece, l, t, r, b, w, h);
        if (w == 0)
            continue;
        patch.pieces[piece] = {uint8_t(w), uint8_t(h), uint16_t(block)};
        out.tiles.resize(size_t(block + spriteBlocks(w, h, out.format)) * SPRITE_BLOCK_BYTES, 0);
        uint8_t *dst = out.tiles.data() + size_t(block) * SPRITE_BLOCK_BYTES;
        for (int py = 0; py < h; py++)
            for (int px = 0; px < w; px++)
            {
                int sx, sy;
                source(piece, px, py, sx, sy);
                const int c = colourOf[size_t(sy * image.width + sx)];
                if (c < 0)
                    continue;
                const int v = index[uint16_t(c)];
                const int tile = (py / 8) * (w / 8) + px / 8, inTile = (py % 8) * 8 + px % 8;
                if (out.format == SpriteFormat::Bpp8)
                    dst[tile * 64 + inTile] = uint8_t(v);
                else
                    dst[tile * 32 + inTile / 2] |= uint8_t(inTile % 2 ? v << 4 : v); // left pixel: low nibble
            }
        block += spriteBlocks(w, h, out.format);
    }
    patch.blocks = uint16_t(block);
    out.ninePatch = patch;
    out.frameCount = NINE_PATCH_PIECES; // the pieces are its frames
    out.frameTicks.assign(NINE_PATCH_PIECES, 1);
    return true;
}

bool bakeArtTiming(const ArtImage &image, const std::string &name, const std::string &path, BakedArt &out,
                   std::vector<std::string> &errors)
{
    out = BakedArt{};
    out.name = name;
    out.has2D = false;
    out.width = out.artWidth = image.width;
    out.height = out.artHeight = image.height;
    out.frameCount = int(image.frames.size());
    out.animations = image.animations;
    return bakeFrameTicks(image, path, out, errors);
}

// --- Files ------------------------------------------------------------------------------------

namespace {

std::string lower(std::string s)
{
    for (char &c : s)
        c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool isArtFile(const fs::path &p)
{
    const std::string ext = lower(p.extension().string());
    return ext == ".aseprite" || ext == ".ase" || ext == ".png";
}

} // namespace

std::vector<std::string> findArtFiles(const std::string &root)
{
    std::vector<std::string> files;
    std::error_code ec;
    if (!fs::is_directory(root, ec))
        return files;
    for (const fs::directory_entry &e : fs::recursive_directory_iterator(root, ec))
        if (e.is_regular_file() && isArtFile(e.path()))
            files.push_back(e.path().generic_string());
    std::sort(files.begin(), files.end());
    return files;
}

std::string artName(const std::string &root, const std::string &path)
{
    fs::path rel = fs::path(path).lexically_relative(fs::path(root));
    if (rel.empty() || rel.string().rfind("..", 0) == 0)
        rel = fs::path(path).filename(); // not under root: just the file name
    rel.replace_extension();
    return rel.generic_string();
}

bool convertArtFile(const std::string &root, const std::string &path, BakedArt &out, std::vector<std::string> &errors,
                    std::vector<std::string> &warnings)
{
    ArtImage image;
    ArtImportSettings settings;
    const std::string ext = lower(fs::path(path).extension().string());
    const bool ok = ext == ".png" ? readPng(path, image, errors) : readAseprite(path, image, errors);
    if (!ok || !readImportSettings(path, settings, errors) || !applyImportSettings(settings, path, image, errors))
        return false;
    if (settings.ninePatch)
    {
        if (!bakeNinePatch(image, *settings.ninePatch, artName(root, path), path, out, errors, warnings) ||
            !applyCycles(settings, path, out, errors))
            return false;
    }
    else if (settings.has2D())
    {
        if (!bakeArt(image, artName(root, path), path, out, errors, warnings) ||
            !applyCycles(settings, path, out, errors))
            return false;
    }
    else if (!bakeArtTiming(image, artName(root, path), path, out, errors))
        return false;
    if (settings.has3D())
    {
        BakedTexture3D texture;
        if (settings.depthMap ? !bakeDepthMap(image, path, texture, errors)
                              : !bakeTexture3D(image, settings.format3D, path, texture, errors, warnings))
            return false;
        out.texture3D = std::move(texture);
    }
    return true;
}

// --- art.cpp -----------------------------------------------------------------------------------

int bitmapMemoryBytes(const std::vector<BakedArt> &art)
{
    int bytes = 0;
    for (const BakedArt &a : art)
        if (a.bitmap)
            bytes += (a.width * a.height + BitmapMemory::BLOCK - 1) / BitmapMemory::BLOCK * BitmapMemory::BLOCK;
    return std::min(bytes, BitmapMemory::MOST_BYTES);
}

std::string artToCpp(const std::vector<BakedArt> &art)
{
    std::ostringstream o;
    o << "// Generated by dlscene from the game's art (docs/learning/art.html). Do not edit.\n\n"
         "#include \"duality/render/textures/texture.h\"\n\n#include <cstdint>\n";
    for (size_t i = 0; i < art.size(); i++)
    {
        const BakedArt &a = art[i];
        const std::string id = std::to_string(i);
        o << "\n// \"" << a.name << "\": " << a.artWidth << "x" << a.artHeight;
        if (!a.has2D)
            o << ", 3D only, " << a.frameCount << (a.frameCount == 1 ? " frame" : " frames") << "\n";
        else if (a.bitmap)
            o << " bitmap, " << a.palette.size() << " colours\n";
        else if (a.ninePatch)
            o << " nine-patch, margins " << int(a.ninePatch->left) << " " << int(a.ninePatch->top) << " "
              << int(a.ninePatch->right) << " " << int(a.ninePatch->bottom) << ", "
              << (a.format == SpriteFormat::Bpp4 ? "4bpp" : "8bpp") << ", " << a.palette.size() << " colours\n";
        else if (a.background)
            o << " background, " << a.palette.size() << " colours, " << a.tileCount << " distinct tiles of "
              << a.cellsWide() * a.cellsHigh() << "\n";
        else
        {
            if (a.width != a.artWidth || a.height != a.artHeight)
                o << " in " << a.width << "x" << a.height;
            o << ", " << (a.format == SpriteFormat::Bpp4 ? "4bpp" : "8bpp") << ", " << a.palette.size()
              << " colours, " << a.frameCount << (a.frameCount == 1 ? " frame" : " frames") << "\n";
        }

        if (a.has2D)
        {
            o << "alignas(4) static const uint16_t dlArtPalette" << id << "[] = {";
            for (size_t k = 0; k < a.palette.size(); k++)
                o << (k % 12 == 0 ? "\n    " : " ") << hex(a.palette[k], 4) << ",";
            if (a.palette.empty())
                o << "0";
            o << "\n};\n";

            o << "alignas(4) static const uint8_t dlArtTiles" << id << "[] = {";
            for (size_t k = 0; k < a.tiles.size(); k++)
                o << (k % 16 == 0 ? "\n    " : " ") << hex(a.tiles[k], 2) << ",";
            o << "\n};\n";
        }
        if (a.texture3D)
            writeTexture3D(o, *a.texture3D, id);

        o << "static const uint16_t dlArtTicks" << id << "[] = {";
        for (size_t k = 0; k < a.frameTicks.size(); k++)
            o << (k % 16 == 0 ? "\n    " : " ") << a.frameTicks[k] << ",";
        o << "\n};\n";

        if (!a.animations.empty())
        {
            o << "static const TextureAnimation dlArtAnims" << id << "[] = {\n";
            for (const ArtAnimation &anim : a.animations)
                o << "    {\"" << cString(anim.name) << "\", " << anim.first << ", " << anim.count
                  << ", AnimationDirection::"
                  << (anim.direction == AnimationDirection::Reverse    ? "Reverse"
                      : anim.direction == AnimationDirection::PingPong ? "PingPong"
                                                                       : "Forward")
                  << "},\n";
            o << "};\n";
        }

        if (a.background && !a.bitmap)
        {
            o << "static const uint16_t dlArtMap" << id << "[] = {";
            for (size_t k = 0; k < a.map.size(); k++)
                o << (k % 12 == 0 ? "\n    " : " ") << hex(a.map[k], 4) << ",";
            o << "\n};\n";
        }

        for (size_t k = 0; k < a.cycles.size(); k++)
        {
            o << "static const uint8_t dlArtCycle" << id << "_" << k << "[] = {";
            for (size_t e = 0; e < a.cycles[k].entries.size(); e++)
                o << (e ? ", " : "") << int(a.cycles[k].entries[e]);
            o << "};\n";
        }
        if (!a.cycles.empty())
        {
            o << "static const PaletteCycle dlArtCycles" << id << "[] = {";
            for (size_t k = 0; k < a.cycles.size(); k++)
                o << (k ? ", " : "") << "{dlArtCycle" << id << "_" << k << ", " << a.cycles[k].entries.size() << ", "
                  << a.cycles[k].ticks << "}";
            o << "};\n";
        }
        if (a.ninePatch)
        {
            const NinePatchData &p = *a.ninePatch;
            o << "static const NinePatchData dlArtNinePatch" << id << " = {" << int(p.left) << ", " << int(p.top)
              << ", " << int(p.right) << ", " << int(p.bottom) << ", " << p.blocks << ", {";
            for (int k = 0; k < NINE_PATCH_PIECES; k++)
                o << (k % 4 == 0 ? "\n    " : " ") << "{" << int(p.pieces[k].width) << ", " << int(p.pieces[k].height)
                  << ", " << p.pieces[k].block << "},";
            o << "\n}};\n";
        }
        o << "static const TextureData dlArtData" << id << " = {SpriteFormat::"
          << (a.format == SpriteFormat::Bpp4 ? "Bpp4" : "Bpp8") << ", " << a.width << ", " << a.height << ", "
          << (a.has2D ? a.palette.size() : 0) << ", " << a.frameCount << ", "
          << (a.has2D ? "dlArtPalette" + id + ", dlArtTiles" + id : std::string("nullptr, nullptr"))
          << ", dlArtTicks" << id << ", " << a.animations.size() << ", "
          << (a.animations.empty() ? std::string("nullptr") : "dlArtAnims" + id);
        if (a.background || !a.cycles.empty() || !a.has2D || a.texture3D || a.ninePatch)
            o << ", TextureKind::"
              << (!a.has2D       ? "Only3D"
                  : a.bitmap     ? "Bitmap"
                  : a.background ? "Background"
                  : a.ninePatch  ? "NinePatch"
                                 : "Sprite")
              << ", " << a.tileCount << ", "
              << (a.background && !a.bitmap ? "dlArtMap" + id : std::string("nullptr"));
        if (!a.cycles.empty() || a.texture3D || a.ninePatch)
            o << ", " << (a.cycles.empty() ? std::string("nullptr") : "dlArtCycles" + id) << ", " << a.cycles.size();
        if (a.texture3D || a.ninePatch)
            o << ", " << (a.texture3D ? "&dlArt3D" + id : std::string("nullptr"));
        if (a.ninePatch)
            o << ", &dlArtNinePatch" << id;
        o << "};\n";
        const std::string quoted = cString(a.name);
        o << "static Texture dlArt" << id << " = Texture::fromData(\"" << quoted << "\", dlArtData" << id << ");\n";
    }
    if (const int bytes = bitmapMemoryBytes(art))
        o << "\n// Where the bitmaps' pixels are copied while they are shown.\n"
             "alignas(4) static uint8_t dlBitmapMemory[" << bytes << "];\n"
             "static const BitmapMemory dlBitmaps(dlBitmapMemory, sizeof dlBitmapMemory);\n";
    return o.str();
}

GeneratedCpp makeArtCpp(const std::string &root)
{
    GeneratedCpp out;
    std::vector<BakedArt> art;
    for (const std::string &file : findArtFiles(root))
    {
        BakedArt baked;
        std::vector<std::string> errors;
        if (convertArtFile(root, file, baked, errors, out.warnings))
        {
            for (const BakedArt &other : art)
                if (other.name == baked.name)
                    errors.push_back(file + ": error: another file is also named '" + baked.name +
                                     "' (only the extension differs)");
            const Texture *t = Texture::find(baked.name.c_str());
            if (t && baked.name == t->name())
                errors.push_back(file + ": error: the game's code already makes a texture named '" + baked.name + "'");
            if (errors.empty())
                art.push_back(std::move(baked));
        }
        out.errors.insert(out.errors.end(), errors.begin(), errors.end());
    }
    if (out.ok())
        out.cpp = artToCpp(art);
    return out;
}
