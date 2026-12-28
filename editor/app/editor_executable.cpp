#include "editor/app/editor_executable.h"

#include "duality/asset_pipeline/project/utf8_path.h"
#include "editor/project/project_list/project_list.h"

#include <SDL3/SDL.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#include <string>

namespace fs = std::filesystem;

std::filesystem::file_time_type editorBuiltAt()
{
    fs::path exe;
#ifdef _WIN32
    wchar_t buffer[MAX_PATH * 4];
    const DWORD n = GetModuleFileNameW(nullptr, buffer, DWORD(std::size(buffer)));
    if (n > 0 && n < std::size(buffer))
        exe = fs::path(std::wstring(buffer, n));
#else
    std::error_code link;
    exe = fs::read_symlink("/proc/self/exe", link); // Linux; elsewhere nothing (no refresh)
#endif
    std::error_code ec;
    const fs::file_time_type t = exe.empty() ? fs::file_time_type::min() : fs::last_write_time(exe, ec);
    return ec ? fs::file_time_type::min() : t;
}

std::string editorEngineFolder()
{
    return normalProjectFolder(utf8Text((utf8Path(SDL_GetBasePath()) / ".." / "..").lexically_normal()));
}
