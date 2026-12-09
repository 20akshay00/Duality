// See toolchain_finder.h.

#include "editor/project/builds/toolchain_finder.h"

#include <algorithm>
#include <cctype>

namespace
{

std::string lower(std::string s)
{
    for (char &c : s)
        c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string forwardSlashes(std::string s)
{
    std::replace(s.begin(), s.end(), '\\', '/');
    while (s.size() > 1 && s.back() == '/')
        s.pop_back();
    return s;
}

std::string trimmed(const std::string &s)
{
    const size_t first = s.find_first_not_of(" \t\r\n");
    if (first == std::string::npos)
        return "";
    return s.substr(first, s.find_last_not_of(" \t\r\n") - first + 1);
}

// An environment variable's path as Windows names it: MSYS2's "/c/x" is "C:/x", and "/opt/x" is
// inside `msys2`.
std::string windowsPath(const std::string &path, const std::string &msys2)
{
    const std::string p = forwardSlashes(path);
    if (p.size() >= 2 && p[0] == '/' && std::isalpha(static_cast<unsigned char>(p[1])) &&
        (p.size() == 2 || p[2] == '/'))
        return std::string(1, char(std::toupper(static_cast<unsigned char>(p[1])))) + ":" + p.substr(2);
    if (!p.empty() && p[0] == '/')
        return msys2 + p;
    return p;
}

// A path as MSYS2's make reads it: inside `msys2` it is "/opt/...", elsewhere "/c/...".
std::string msysForm(const std::string &path, const std::string &msys2)
{
    if (!msys2.empty() && path.size() > msys2.size() && path[msys2.size()] == '/' &&
        lower(path.substr(0, msys2.size())) == lower(msys2))
        return path.substr(msys2.size());
    return msysPath(path);
}

bool isWindows(const ToolchainSearch &search) { return search.host == BuildHost::Windows; }

// Windows' "C:/msys64" listed again as "c:/MSYS64" is the same place.
bool sameFolders(const ToolchainPaths &a, const ToolchainPaths &b)
{
    return lower(a.msys2) == lower(b.msys2) && lower(a.wonderful) == lower(b.wonderful) &&
           lower(a.blocksds) == lower(b.blocksds);
}

// An empty folder filled in the way the build would find it.
ToolchainPaths completed(ToolchainPaths paths, const ToolchainSearch &search, ToolchainProbe &probe)
{
    paths.msys2 = forwardSlashes(paths.msys2);
    paths.wonderful = forwardSlashes(paths.wonderful);
    paths.blocksds = forwardSlashes(paths.blocksds);
    if (isWindows(search))
    {
        if (paths.msys2.empty())
            paths.msys2 = search.msys2Installs.empty() ? "C:/msys64" : forwardSlashes(search.msys2Installs.front());
        if (paths.wonderful.empty())
            paths.wonderful = paths.msys2 + "/opt/wonderful";
    }
    else
    {
        paths.msys2.clear();
        if (paths.wonderful.empty())
            paths.wonderful = "/opt/wonderful";
    }
    if (paths.blocksds.empty())
    {
        // duality.mk's order: a BlocksDS of its own first, then Wonderful's.
        const bool own = !isWindows(search) && probe.isFile("/opt/blocksds/core/libs/libnds/lib/libnds9.a");
        paths.blocksds = own ? "/opt/blocksds/core" : paths.wonderful + "/thirdparty/blocksds/core";
    }
    return paths;
}

// Why these folders can't build, or "" if they can.
std::string problemOf(const ToolchainPaths &paths, const ToolchainSearch &search, ToolchainProbe &probe)
{
    const std::string exe = isWindows(search) ? ".exe" : "";
    if (isWindows(search))
    {
        if (!probe.isFile(paths.msys2 + "/usr/bin/bash.exe"))
            return "no MSYS2 at " + paths.msys2;
        if (!probe.isFile(paths.msys2 + "/usr/bin/make.exe"))
            return "the MSYS2 at " + paths.msys2 + " has no make (in its terminal: pacman -S make)";
    }
    const std::string gcc = paths.wonderful + "/toolchain/gcc-arm-none-eabi/bin/arm-none-eabi-gcc" + exe;
    if (!probe.isFile(gcc))
        return "no ARM GCC in " + paths.wonderful;
    if (std::string why; !probe.runs(gcc, paths.wonderful + "/bin", why))
        return "ARM GCC in " + paths.wonderful + " doesn't run" + (why.empty() ? "" : ": " + why);
    if (!probe.isFile(paths.blocksds + "/libs/libnds/lib/libnds9.a"))
        return "no BlocksDS libnds in " + paths.blocksds;
    if (!probe.isFile(paths.blocksds + "/tools/ndstool/ndstool" + exe))
        return "no ndstool in " + paths.blocksds;
    return "";
}

} // namespace

const char *toolchainSourceName(ToolchainSource source)
{
    switch (source)
    {
    case ToolchainSource::Settings:
        return "Editor settings";
    case ToolchainSource::Environment:
        return "Environment variables";
    case ToolchainSource::StandardInstall:
        return "Standard install";
    case ToolchainSource::Bundled:
        return "duality's toolchain/";
    }
    return "";
}

const ToolchainCandidate *ToolchainReport::chosen() const
{
    return !tried.empty() && tried.back().problem.empty() ? &tried.back() : nullptr;
}

ToolchainReport findToolchain(const ToolchainSearch &search, ToolchainProbe &probe)
{
    std::vector<std::pair<ToolchainSource, ToolchainPaths>> places;
    if (!search.settings.empty())
        places.push_back({ToolchainSource::Settings, search.settings});
    if (!search.environmentBlocksds.empty() || !search.environmentWonderful.empty())
    {
        ToolchainPaths p;
        if (isWindows(search))
        {
            p.msys2 = search.msys2Installs.empty() ? "C:/msys64" : forwardSlashes(search.msys2Installs.front());
            if (!search.environmentWonderful.empty())
                p.wonderful = windowsPath(search.environmentWonderful, p.msys2);
            if (!search.environmentBlocksds.empty())
                p.blocksds = windowsPath(search.environmentBlocksds, p.msys2);
        }
        else
            p = {"", search.environmentWonderful, search.environmentBlocksds};
        places.push_back({ToolchainSource::Environment, p});
    }
    if (isWindows(search))
        for (const std::string &msys2 : search.msys2Installs)
            places.push_back({ToolchainSource::StandardInstall, {msys2, "", ""}});
    else
        places.push_back({ToolchainSource::StandardInstall, {}});
    const std::string bundled = forwardSlashes(search.engineFolder) + "/toolchain";
    if (isWindows(search))
        places.push_back({ToolchainSource::Bundled, {bundled + "/msys64", "", ""}});
    else
        places.push_back({ToolchainSource::Bundled, {"", bundled + "/wonderful", bundled + "/wonderful/thirdparty/blocksds/core"}});

    ToolchainReport report;
    const std::string lock = probe.readFile(bundled + "/toolchain.lock");
    report.testedVersion = lockedBlocksdsVersion(lock);
    if (!isWindows(search))
    {
        const std::string bootstrap = lockedBootstrap(lock);
        report.bundledInstallable = !bootstrap.empty() && probe.isFile(bundled + "/packages/" + bootstrap);
        report.bundledInstalled = probe.isFile(bundled + "/wonderful/bin/wf-pacman");
    }
    for (const auto &[source, given] : places)
    {
        const ToolchainPaths paths = completed(given, search, probe);
        const bool seen = std::any_of(report.tried.begin(), report.tried.end(),
                                      [&](const ToolchainCandidate &c) { return sameFolders(c.paths, paths); });
        if (seen)
            continue;
        ToolchainCandidate c{source, paths, problemOf(paths, search, probe), ""};
        if (c.problem.empty())
            c.blocksdsVersion = trimmed(probe.readFile(paths.blocksds + "/version.txt"));
        report.tried.push_back(c);
        if (c.problem.empty())
            break;
    }
    return report;
}

std::string noToolchainMessage(const ToolchainReport &report)
{
    std::string text = "No toolchain for DS builds was found. Tried:";
    for (const ToolchainCandidate &c : report.tried)
        text += std::string("\n  ") + toolchainSourceName(c.source) + ": " + c.problem;
    if (report.bundledInstallable && report.bundledInstalled)
        return text + "\nduality's own toolchain is installed but doesn't work: its install failed, or "
                      "duality's folder moved. Edit > Reinstall toolchain installs it again.";
    text +="\nSet its folders in Edit > Editor settings, Paths, or use the release's full zip "
            "(its name ends in -full.zip), which carries a toolchain that needs no setup.";
    return text;
}

std::string versionWarning(const ToolchainReport &report)
{
    const ToolchainCandidate *c = report.chosen();
    if (!c || c->blocksdsVersion.empty() || report.testedVersion.empty() || c->blocksdsVersion == report.testedVersion)
        return "";
    return "Builds use BlocksDS " + c->blocksdsVersion + ", but this release was tested with " +
           report.testedVersion + " (the one in duality's toolchain folder). If a build fails, set "
           "that one in Edit > Editor settings, Paths.";
}

namespace
{

// The rest of the first line of `lockText` that starts with `prefix`, trimmed; "" if none does.
std::string lockLine(const std::string &lockText, const std::string &prefix)
{
    size_t at = 0;
    while (at < lockText.size())
    {
        size_t end = lockText.find('\n', at);
        if (end == std::string::npos)
            end = lockText.size();
        const std::string line = lockText.substr(at, end - at);
        if (line.rfind(prefix, 0) == 0)
            return trimmed(line.substr(prefix.size()));
        at = end + 1;
    }
    return "";
}

} // namespace

std::string lockedBlocksdsVersion(const std::string &lockText)
{
    return lockLine(lockText, "blocksds ");
}

std::string lockedBootstrap(const std::string &lockText)
{
    const std::string archive = lockLine(lockText, "archive wf-bootstrap");
    return archive.empty() ? "" : "wf-bootstrap" + archive.substr(0, archive.find(' '));
}

EnvironmentChanges toolchainEnvironment(const ToolchainPaths &paths, const std::string &engineFolder, BuildHost host)
{
    if (paths.empty())
        return {};
    if (host != BuildHost::Windows)
        return {{"WONDERFUL_TOOLCHAIN", paths.wonderful}, {"BLOCKSDS", paths.blocksds}};
    std::string msys2 = paths.msys2;
    std::replace(msys2.begin(), msys2.end(), '/', '\\');
    EnvironmentChanges changes = {{"DL_MSYS2", msys2},
                                  {"WONDERFUL_TOOLCHAIN", msysForm(paths.wonderful, paths.msys2)},
                                  {"BLOCKSDS", msysForm(paths.blocksds, paths.msys2)}};
    if (lower(paths.msys2) == lower(forwardSlashes(engineFolder) + "/toolchain/msys64"))
        changes.push_back({"HOME", std::nullopt});
    return changes;
}

std::string folderSpaceProblem(const std::string &what, const std::string &folder)
{
    if (folder.find(' ') == std::string::npos)
        return "";
    return what + " is in a folder whose path has a space (" + folder +
           "), and make can't build there. Move it to a path without spaces.";
}
