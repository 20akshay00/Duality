// See toolchain_here.h.

#include "editor/project/builds/toolchain_here.h"

#include "duality/asset_pipeline/project/utf8_path.h"
#include "editor/project/builds/run_process.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace
{

class ProbeHere : public ToolchainProbe
{
public:
    bool isFile(const std::string &path) override
    {
        std::error_code ignored;
        return std::filesystem::is_regular_file(utf8Path(path), ignored);
    }

    std::string readFile(const std::string &path) override
    {
        std::ifstream in(utf8Path(path), std::ios::binary);
        std::stringstream text;
        text << in.rdbuf();
        return text.str();
    }

    bool runs(const std::string &program, const std::string &pathFolder, std::string &why) override
    {
#ifdef _WIN32
        std::string folder = pathFolder;
        std::replace(folder.begin(), folder.end(), '/', '\\');
        const char separator = ';';
#else
        const std::string &folder = pathFolder;
        const char separator = ':';
#endif
        const char *path = std::getenv("PATH");
        const ProcessResult r =
            runProcess({program, "--version"}, "", "", {{"PATH", folder + separator + (path ? path : "")}});
        if (r.started && r.exitCode == 0)
            return true;
        why = r.output.substr(0, r.output.find('\n')); // the first line says it
        if (why.empty())
            why = "exit code " + std::to_string(r.exitCode);
        return false;
    }
};

std::string environment(const char *name)
{
    const char *value = std::getenv(name);
    return value ? value : "";
}

#ifdef _WIN32
// MSYS2's installer lists each install under Uninstall, named "MSYS2 64bit" and the like.
void addListedMsys2(HKEY root, std::vector<std::string> &installs)
{
    HKEY uninstall;
    if (RegOpenKeyExW(root, L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall", 0, KEY_READ, &uninstall) !=
        ERROR_SUCCESS)
        return;
    wchar_t name[256];
    for (DWORD i = 0;; i++)
    {
        DWORD length = 256;
        if (RegEnumKeyExW(uninstall, i, name, &length, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS)
            break;
        wchar_t shown[256], location[MAX_PATH];
        DWORD shownSize = sizeof shown, locationSize = sizeof location;
        if (RegGetValueW(uninstall, name, L"DisplayName", RRF_RT_REG_SZ, nullptr, shown, &shownSize) != ERROR_SUCCESS ||
            std::wstring(shown).rfind(L"MSYS2", 0) != 0)
            continue;
        if (RegGetValueW(uninstall, name, L"InstallLocation", RRF_RT_REG_SZ, nullptr, location, &locationSize) !=
            ERROR_SUCCESS)
            continue;
        std::string folder = utf8Text(std::filesystem::path(location));
        std::replace(folder.begin(), folder.end(), '\\', '/');
        installs.push_back(folder);
    }
    RegCloseKey(uninstall);
}
#endif

} // namespace

ToolchainReport findToolchainHere(const std::string &engineFolder, const ToolchainPaths &settings)
{
    ToolchainSearch search;
    search.settings = settings;
    search.environmentBlocksds = environment("BLOCKSDS");
    search.environmentWonderful = environment("WONDERFUL_TOOLCHAIN");
    search.engineFolder = engineFolder;
#ifdef _WIN32
    search.msys2Installs = {"C:/msys64"};
    addListedMsys2(HKEY_CURRENT_USER, search.msys2Installs);
    addListedMsys2(HKEY_LOCAL_MACHINE, search.msys2Installs);
#endif
    ProbeHere probe;
    return findToolchain(search, probe);
}
