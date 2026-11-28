#include "editor/project/asset_report.h"

#include <cstdio>

namespace {

constexpr int SPRITE_VRAM = 128 * 1024; // sprite tiles per screen (docs/art.html)
constexpr int BACKGROUND_TILES = 1024;          // background tiles per screen, 8bpp, 64 B each
constexpr double LONG_EFFECT = 3.0;     // seconds: past this, music is usually smaller

std::string format(const char *f, double a)
{
    char text[64];
    std::snprintf(text, sizeof text, f, a);
    return text;
}

std::string percent(double part, double whole) { return format(whole > 0 ? "%.1f %%" : "-", 100.0 * part / whole); }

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
    if (art.background)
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
    if (art.partialAlphaPixels > 0)
        r.warnings.push_back(std::to_string(art.partialAlphaPixels) +
                             " half-transparent pixels are drawn opaque: the DS has no per-pixel alpha.");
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
