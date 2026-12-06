// UTF-8 text <-> std::filesystem::path. The pipeline and the editor keep paths as UTF-8
// std::strings (SDL's dialogs give UTF-8); on Windows a path built from a plain std::string would
// read it in the local code page instead, and mangle any non-ASCII name.

#pragma once

#include <filesystem>
#include <string>

inline std::filesystem::path utf8Path(const std::string &text)
{
    return std::filesystem::path(std::u8string(text.begin(), text.end()));
}

inline std::string utf8Text(const std::filesystem::path &path)
{
    const std::u8string s = path.u8string();
    return std::string(s.begin(), s.end());
}
