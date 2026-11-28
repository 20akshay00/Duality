#include "duality/tools/art_import_settings.h"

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
        else
            return error("unknown setting \"" + it.key() + "\" (known: progressFrames, fill)");
    }
    if (j.contains("fill") && out.progressFrames == 0)
        return error("\"fill\" goes with \"progressFrames\"");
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

bool applyImportSettings(const ArtImportSettings &settings, const std::string &path, ArtImage &image,
                         std::vector<std::string> &errors)
{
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
