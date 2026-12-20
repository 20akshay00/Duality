#include "duality/asset_pipeline/art/art_import_settings.h"

#include "duality/asset_pipeline/project/color_text.h"
#include "duality/render/textures/nine_patch.h"
#include "third_party/nlohmann/json.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace {

struct FillName
{
    const char *name;
    ProgressFill fill;
};
const FillName FILLS[] = {{"LeftToRight", ProgressFill::LeftToRight},
                          {"RightToLeft", ProgressFill::RightToLeft},
                          {"TopToBottom", ProgressFill::TopToBottom},
                          {"BottomToTop", ProgressFill::BottomToTop}};

bool opaque(const Rgba &p) { return p.a >= 128; } // as the baker decides

} // namespace

std::string importSettingsPath(const std::string &imagePath)
{
    fs::path p = fs::path(imagePath);
    p.replace_extension(".import.json");
    return p.generic_string();
}

bool parseImportSettings(const std::string &text, const std::string &path, ArtImportSettings &out,
                         std::vector<std::string> &errors)
{
    out = {};
    const auto error = [&](const std::string &message) {
        errors.push_back(path + ": error: " + message);
        return false;
    };
    const nlohmann::json j = nlohmann::json::parse(text, nullptr, false, /*ignore_comments=*/true);
    if (!j.is_object())
        return error("not a JSON object (import settings are { \"progressFrames\": 17, \"fill\": \"LeftToRight\" })");
    for (auto it = j.begin(); it != j.end(); ++it)
    {
        if (it.key() == "progressFrames")
        {
            if (!it.value().is_number_integer() || it.value().get<int>() < 2 ||
                it.value().get<int>() > MAX_PROGRESS_FRAMES)
                return error("\"progressFrames\" is a whole number from 2 to " + std::to_string(MAX_PROGRESS_FRAMES));
            out.progressFrames = it.value().get<int>();
        }
        else if (it.key() == "fill")
        {
            bool known = false;
            for (const FillName &f : FILLS)
                if (it.value().is_string() && it.value().get<std::string>() == f.name)
                {
                    out.fill = f.fill;
                    known = true;
                }
            if (!known)
                return error("\"fill\" is LeftToRight, RightToLeft, TopToBottom or BottomToTop");
        }
        else if (it.key() == "cycles")
        {
            const char *shape = "\"cycles\" is a list like [ { \"colors\": [\"#1040a0\", \"#2060c0\"], \"fps\": 8 } ]";
            if (!it.value().is_array())
                return error(shape);
            for (const nlohmann::json &c : it.value())
            {
                if (!c.is_object() || !c.contains("colors") || !c["colors"].is_array())
                    return error(shape);
                ArtCycle cycle;
                for (const nlohmann::json &colour : c["colors"])
                {
                    Color parsed;
                    if (!colour.is_string() || !parseColor(colour.get<std::string>(), parsed))
                        return error("a cycle's colours are written \"#rrggbb\"");
                    cycle.colors.push_back(uint16_t(parsed.value & 0x7FFF));
                }
                if (cycle.colors.size() < 2 || cycle.colors.size() > 255)
                    return error("a cycle has 2 to 255 colours");
                for (auto k = c.begin(); k != c.end(); ++k)
                    if (k.key() != "colors" && k.key() != "fps")
                        return error("unknown cycle setting \"" + k.key() + "\" (known: colors, fps)");
                if (c.contains("fps"))
                {
                    if (!c["fps"].is_number_integer() || c["fps"].get<int>() < 1 || c["fps"].get<int>() > 60)
                        return error("a cycle's \"fps\" is a whole number from 1 to 60");
                    cycle.fps = c["fps"].get<int>();
                }
                out.cycles.push_back(cycle);
            }
            if (out.cycles.size() > 16)
                return error("at most 16 cycles per image");
        }
        else if (it.key() == "use")
        {
            const std::string use = it.value().is_string() ? it.value().get<std::string>() : "";
            if (use == "2d")
                out.use = ArtUse::TwoD;
            else if (use == "3d")
                out.use = ArtUse::ThreeD;
            else if (use == "both")
                out.use = ArtUse::Both;
            else
                return error("\"use\" is \"2d\", \"3d\" or \"both\"");
        }
        else if (it.key() == "format3d")
        {
            TexelFormat format;
            if (!it.value().is_string() || !texelFormatFromName(it.value().get<std::string>().c_str(), format))
                return error("\"format3d\" is A3I5, A5I3, Palette4, Palette16, Palette256, Compressed4x4 or Direct");
            out.format3D = format;
        }
        else if (it.key() == "depthMap")
        {
            if (!it.value().is_boolean())
                return error("\"depthMap\" is true or false");
            out.depthMap = it.value().get<bool>();
        }
        else if (it.key() == "ninePatch")
        {
            const auto &v = it.value();
            bool ok = v.is_array() && v.size() == 4;
            for (size_t i = 0; ok && i < 4; i++)
                ok = v[i].is_number_integer() && nine_patch::legalMargin(v[i].get<int>());
            if (!ok)
                return error("\"ninePatch\" is [left, top, right, bottom], each 8, 16 or 32");
            out.ninePatch = std::array<int, 4>{v[0].get<int>(), v[1].get<int>(), v[2].get<int>(), v[3].get<int>()};
        }
        else if (it.key() == "frameSize")
        {
            const auto &v = it.value();
            bool ok = v.is_array() && v.size() == 2;
            for (size_t i = 0; ok && i < 2; i++)
            {
                const int side = v[i].is_number_integer() ? v[i].get<int>() : 0;
                ok = side == 8 || side == 16 || side == 32 || side == 64; // a hardware sprite's sides
            }
            if (!ok)
                return error("\"frameSize\" is [width, height], each 8, 16, 32 or 64");
            out.frameSize = std::array<int, 2>{v[0].get<int>(), v[1].get<int>()};
        }
        else
            return error("unknown setting \"" + it.key() +
                         "\" (known: progressFrames, fill, cycles, use, format3d, depthMap, ninePatch, frameSize)");
    }
    if (out.depthMap)
    {
        if (j.contains("use") && out.use != ArtUse::ThreeD)
            return error("a \"depthMap\" is 3D only: leave out \"use\" or make it \"3d\"");
        if (out.format3D || out.progressFrames > 0 || !out.cycles.empty())
            return error("\"depthMap\" goes with none of \"format3d\", \"progressFrames\" and \"cycles\"");
        out.use = ArtUse::ThreeD;
    }
    if (out.ninePatch && (out.use != ArtUse::TwoD || out.progressFrames > 0))
        return error("\"ninePatch\" is 2D only, and not a progress bar: it goes with neither \"use\" "
                     "(\"3d\" or \"both\") nor \"progressFrames\"");
    if (out.frameSize && (out.use != ArtUse::TwoD || out.progressFrames > 0 || out.ninePatch))
        return error("\"frameSize\" is a 2D sheet: it goes with none of \"use\" (\"3d\" or \"both\"), "
                     "\"progressFrames\" and \"ninePatch\"");
    if (j.contains("fill") && out.progressFrames == 0)
        return error("\"fill\" goes with \"progressFrames\"");
    if (out.format3D && out.use == ArtUse::TwoD)
        return error("\"format3d\" goes with \"use\": \"3d\" or \"both\"");
    if (out.use == ArtUse::ThreeD && (out.progressFrames > 0 || !out.cycles.empty()))
        return error("\"progressFrames\" and \"cycles\" are for 2D: they go with \"use\": \"2d\" or \"both\"");
    return true;
}

bool applyCycles(const ArtImportSettings &settings, const std::string &path, BakedArt &art,
                 std::vector<std::string> &errors)
{
    for (const ArtCycle &c : settings.cycles)
    {
        BakedCycle baked;
        baked.ticks = std::max(1, 60 / c.fps);
        for (uint16_t colour : c.colors)
        {
            const auto at = std::find(art.palette.begin(), art.palette.end(), colour);
            if (at == art.palette.end())
            {
                errors.push_back(path + ": error: the cycle colour " + colorText(Color(colour)) +
                                 " isn't in the image (its colours are compared at 5 bits a channel)");
                return false;
            }
            baked.entries.push_back(uint8_t(at - art.palette.begin() + 1));
        }
        art.cycles.push_back(baked);
    }
    return true;
}

bool readImportSettings(const std::string &imagePath, ArtImportSettings &out, std::vector<std::string> &errors)
{
    out = {};
    const std::string path = importSettingsPath(imagePath);
    std::error_code ec;
    if (!fs::exists(fs::path(path), ec))
        return true;
    std::ifstream in(fs::path(path), std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    return parseImportSettings(text.str(), path, out, errors);
}

namespace {

// A sheet of frames cut into its cells, left to right, then top to bottom (frameSize).
bool cutSheet(std::array<int, 2> cell, const std::string &path, ArtImage &image, std::vector<std::string> &errors)
{
    const int w = cell[0], h = cell[1];
    if (image.frames.size() != 1 || image.width % w != 0 || image.height % h != 0)
    {
        errors.push_back(path + ": error: a sheet (frameSize " + std::to_string(w) + "x" + std::to_string(h) +
                         ") is one image whose width and height are multiples of its cell's, not " +
                         std::to_string(image.frames.size()) + " frame(s) of " + std::to_string(image.width) + "x" +
                         std::to_string(image.height));
        return false;
    }
    const std::vector<Rgba> sheet = image.frames[0];
    const int sheetWidth = image.width;
    image.frames.clear();
    for (int top = 0; top < image.height; top += h)
        for (int left = 0; left < sheetWidth; left += w)
        {
            std::vector<Rgba> frame(size_t(w * h));
            for (int y = 0; y < h; y++)
                for (int x = 0; x < w; x++)
                    frame[size_t(y * w + x)] = sheet[size_t((top + y) * sheetWidth + left + x)];
            image.frames.push_back(std::move(frame));
        }
    image.width = w;
    image.height = h;
    image.durationsMs.assign(image.frames.size(), 100);
    image.animations.clear(); // stills, not an animation
    return true;
}

} // namespace

bool applyImportSettings(const ArtImportSettings &settings, const std::string &path, ArtImage &image,
                         std::vector<std::string> &errors)
{
    if (settings.frameSize)
        return cutSheet(*settings.frameSize, path, image, errors);
    if (settings.progressFrames == 0)
        return true;
    if (image.frames.size() != 1)
    {
        errors.push_back(path + ": error: a progress bar (progressFrames) is one image of the full bar, not " +
                         std::to_string(image.frames.size()) + " frames");
        return false;
    }
    const std::vector<Rgba> full = image.frames[0];
    const bool horizontal = settings.fill == ProgressFill::LeftToRight || settings.fill == ProgressFill::RightToLeft;

    // The opaque part along the fill direction: [lo, hi).
    int lo = horizontal ? image.width : image.height, hi = 0;
    for (int y = 0; y < image.height; y++)
        for (int x = 0; x < image.width; x++)
            if (opaque(full[size_t(y * image.width + x)]))
            {
                const int at = horizontal ? x : y;
                lo = std::min(lo, at);
                hi = std::max(hi, at + 1);
            }
    if (hi <= lo)
    {
        errors.push_back(path + ": error: a progress bar (progressFrames) needs opaque pixels to fill");
        return false;
    }

    // Frame k shows the first round(k * length / (n - 1)) pixels from the start side.
    const int n = settings.progressFrames, length = hi - lo;
    image.frames.clear();
    for (int k = 0; k < n; k++)
    {
        const int shown = (k * length * 2 + (n - 1)) / (2 * (n - 1)); // rounded
        std::vector<Rgba> frame = full;
        for (int y = 0; y < image.height; y++)
            for (int x = 0; x < image.width; x++)
            {
                int from = 0; // how far from the start side, inside the opaque span
                switch (settings.fill)
                {
                case ProgressFill::LeftToRight: from = x - lo; break;
                case ProgressFill::RightToLeft: from = hi - 1 - x; break;
                case ProgressFill::TopToBottom: from = y - lo; break;
                case ProgressFill::BottomToTop: from = hi - 1 - y; break;
                }
                if (from >= shown)
                    frame[size_t(y * image.width + x)] = Rgba{};
            }
        image.frames.push_back(std::move(frame));
    }
    image.durationsMs.assign(size_t(n), 100);
    image.animations.clear(); // levels, not an animation
    return true;
}
