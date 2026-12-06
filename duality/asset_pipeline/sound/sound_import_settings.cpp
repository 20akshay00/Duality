#include "duality/asset_pipeline/sound/sound_import_settings.h"

#include "duality/asset_pipeline/art/art_import_settings.h" // importSettingsPath

#include "third_party/nlohmann/json.hpp"

#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

bool parseSoundImportSettings(const std::string &text, const std::string &path, SoundImportSettings &out,
                              std::vector<std::string> &errors)
{
    using json = nlohmann::json;
    out = {};
    json doc;
    try
    {
        doc = json::parse(text, nullptr, true, true); // comments allowed
    }
    catch (const json::parse_error &e)
    {
        errors.push_back(path + ": error: not JSON: " + e.what());
        return false;
    }
    if (!doc.is_object())
    {
        errors.push_back(path + ": error: expected { \"stream\": ..., \"loopStart\": ... }");
        return false;
    }
    const size_t before = errors.size();
    for (auto it = doc.begin(); it != doc.end(); ++it)
    {
        const std::string &key = it.key();
        const json &v = it.value();
        if (key == "stream")
        {
            if (!v.is_boolean())
                errors.push_back(path + ": error: \"stream\" is true or false");
            else
                out.stream = v.get<bool>() ? 1 : 0;
        }
        else if (key == "loopStart")
        {
            if (!v.is_number() || v.get<double>() < 0)
                errors.push_back(path + ": error: \"loopStart\" is seconds from the start (0 or more)");
            else
                out.loopStart = v.get<double>();
        }
        else if (key == "rate")
        {
            if (!v.is_number_integer() || v.get<int>() < 4000 || v.get<int>() > 32768)
                errors.push_back(path + ": error: \"rate\" is in Hz, 4000 to 32768");
            else
                out.rate = v.get<int>();
        }
        else if (key == "mono")
        {
            if (!v.is_boolean())
                errors.push_back(path + ": error: \"mono\" is true or false");
            else
                out.mono = v.get<bool>();
        }
        else
            errors.push_back(path + ": error: unknown key '" + key + "' (stream, loopStart, rate, mono)");
    }
    return errors.size() == before;
}

bool readSoundImportSettings(const std::string &soundPath, SoundImportSettings &out, std::vector<std::string> &errors)
{
    out = {};
    const std::string path = importSettingsPath(soundPath);
    std::error_code ec;
    if (!fs::exists(fs::path(path), ec))
        return true;
    std::ifstream in(fs::path(path), std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    return parseSoundImportSettings(text.str(), path, out, errors);
}
