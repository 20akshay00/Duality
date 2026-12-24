#include "duality/asset_pipeline/fonts/runtime_font.h"

#include <algorithm>
#include <filesystem>

RuntimeFont::RuntimeFont(BakedFont baked) : baked_(std::move(baked))
{
    font_ = std::make_unique<Font>(baked_.name.c_str(), baked_.lineHeight, 32, int(baked_.glyphs.size()),
                                   baked_.glyphs.data(), baked_.pixels.data());
}

std::vector<std::unique_ptr<RuntimeFont>> loadFontFolders(const std::vector<std::string> &folders,
                                                          std::vector<std::string> &errors)
{
    std::vector<std::unique_ptr<RuntimeFont>> out;
    for (BakedFont &baked : convertFontFolders(folders, errors))
        if (!Font::find(baked.name.c_str())) // compiled in (an engine font), or an earlier folder's
            out.push_back(std::make_unique<RuntimeFont>(std::move(baked)));
    return out;
}

std::vector<BakedFont> convertFontFolders(const std::vector<std::string> &folders, std::vector<std::string> &errors)
{
    namespace fs = std::filesystem;
    std::vector<BakedFont> out;
    for (const std::string &folder : folders)
    {
        std::error_code ec;
        if (!fs::is_directory(folder, ec))
            continue;
        std::vector<std::string> paths;
        for (const fs::directory_entry &e : fs::directory_iterator(folder, ec))
        {
            const std::string file = e.path().filename().string();
            if (e.is_regular_file() && file.size() > 10 && file.ends_with(".font.json"))
                paths.push_back(e.path().generic_string());
        }
        std::sort(paths.begin(), paths.end());
        for (const std::string &path : paths)
        {
            BakedFont baked;
            if (convertFontFile(path, baked, errors))
                out.push_back(std::move(baked));
        }
    }
    return out;
}
