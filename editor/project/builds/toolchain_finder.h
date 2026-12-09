// Which toolchain a build uses (docs/toolchain-plan.md, "Finding an existing install first"). The
// places are tried in order and the first that works is used:
//
//   1. Settings      the paths in Edit > Editor settings, Paths (an empty one is filled in as below)
//   2. Environment   BLOCKSDS and WONDERFUL_TOOLCHAIN, as duality.mk reads them
//   3. Standard      a toolchain installed where its installer puts it: /opt/wonderful and
//      install       /opt/blocksds/core; on Windows C:\msys64 and each MSYS2 Windows lists as
//                    installed, with Wonderful at its /opt/wonderful
//   4. Bundled       duality's own toolchain/ (the release's full zip)
//
// "Works" means ARM GCC runs and BlocksDS's libnds and ndstool are there (and on Windows MSYS2's
// bash and make), not that a folder exists: a Linux install whose folder moved fails here, where
// the editor can say so, instead of in make. devkitPro's libnds isn't BlocksDS's and doesn't count.
//
// Plain C++: the file checks and the program runs go through ToolchainProbe, faked in
// tests/editor/project/.

#pragma once

#include "editor/project/builds/build_command.h"
#include "editor/project/builds/run_process.h"

#include <string>
#include <vector>

enum class ToolchainSource : unsigned char
{
    Settings,
    Environment,
    StandardInstall,
    Bundled,
};
const char *toolchainSourceName(ToolchainSource source); // "Editor settings", ...

// The folders of one toolchain: UTF-8, '/' separators, as Windows names them on Windows.
struct ToolchainPaths
{
    std::string msys2;     // Windows only: the MSYS2 that runs make; "" elsewhere
    std::string wonderful; // Wonderful's root: toolchain/gcc-arm-none-eabi/bin/ holds ARM GCC
    std::string blocksds;  // BlocksDS's core: libs/libnds, tools/ndstool, version.txt

    bool empty() const { return msys2.empty() && wonderful.empty() && blocksds.empty(); }
    bool operator==(const ToolchainPaths &) const = default;
};

struct ToolchainCandidate
{
    ToolchainSource source = ToolchainSource::StandardInstall;
    ToolchainPaths paths;
    std::string problem;         // why it doesn't work; "" if it does
    std::string blocksdsVersion; // BlocksDS's version.txt ("v2.0.1"); "" if unread
};

struct ToolchainReport
{
    std::vector<ToolchainCandidate> tried; // in order; the last one tried works, or none does
    std::string testedVersion; // the BlocksDS version in toolchain/toolchain.lock (full zips); "" if none
    // Linux and macOS full zips carry package files that tools/toolchain/install.sh installs into
    // toolchain/wonderful (the plan's D2). Installable: the bootstrap archive the lock names is in
    // toolchain/packages. Installed: toolchain/wonderful exists, whether or not it works.
    bool bundledInstallable = false;
    bool bundledInstalled = false;
    const ToolchainCandidate *chosen() const;
};

class ToolchainProbe
{
public:
    virtual ~ToolchainProbe() = default;
    virtual bool isFile(const std::string &path) = 0;
    virtual std::string readFile(const std::string &path) = 0; // "" if missing
    // Runs `program --version` with `pathFolder` first on PATH. False and why if it fails.
    virtual bool runs(const std::string &program, const std::string &pathFolder, std::string &why) = 0;
};

struct ToolchainSearch
{
    BuildHost host = BuildHost::ThisOne;
    ToolchainPaths settings;
    std::string environmentBlocksds;  // $BLOCKSDS, "" if unset
    std::string environmentWonderful; // $WONDERFUL_TOOLCHAIN, "" if unset
    std::vector<std::string> msys2Installs; // Windows: C:/msys64, then any the OS lists as installed
    std::string engineFolder;               // duality's folder, whose toolchain/ is the bundled one
};

ToolchainReport findToolchain(const ToolchainSearch &search, ToolchainProbe &probe);

// What to tell someone when nothing works: what is missing, and the two ways out.
std::string noToolchainMessage(const ToolchainReport &report);

// When the chosen toolchain's BlocksDS isn't the one the release was tested with: the warning, else "".
std::string versionWarning(const ToolchainReport &report);

// toolchain.lock's "blocksds VERSION" line (tools/toolchain/common.sh writes it): VERSION, or "".
std::string lockedBlocksdsVersion(const std::string &lockText);

// toolchain.lock's Wonderful bootstrap archive ("archive wf-bootstrap-x86_64.tar.gz SHA256"): its name,
// or "".
std::string lockedBootstrap(const std::string &lockText);

// The environment a build gets so make uses `paths` (BLOCKSDS, WONDERFUL_TOOLCHAIN, and on Windows
// DL_MSYS2 for tools/build.cmd). The bundled MSYS2 also gets no HOME, so its shell keeps its home
// inside the folder (the plan's hygiene rule). Nothing for empty paths.
EnvironmentChanges toolchainEnvironment(const ToolchainPaths &paths, const std::string &engineFolder,
                                        BuildHost host = BuildHost::ThisOne);

// make can't build in a folder whose path has a space; "C:/Users/First Last/Downloads" is a likely
// place to unzip a release. The message for that folder, or "" if it is fine.
std::string folderSpaceProblem(const std::string &what, const std::string &folder);
