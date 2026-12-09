// Tests for the toolchain search (editor/project/builds/toolchain_finder.h): the order of the
// places, that a folder must work and not only exist, and the environment a build gets.

#include "editor/project/builds/toolchain_finder.h"
#include "tests/check.h"

#include <map>
#include <set>

namespace
{

// Files that exist, and the ARM GCCs that run.
struct FakeProbe : ToolchainProbe
{
    std::set<std::string> files;
    std::set<std::string> running;
    bool isFile(const std::string &path) override { return files.count(path) > 0; }
    std::map<std::string, std::string> contents; // files whose text isn't "v2.0.1"
    std::string readFile(const std::string &path) override
    {
        if (contents.count(path))
            return contents.at(path);
        return files.count(path) ? "v2.0.1\n" : "";
    }
    bool runs(const std::string &program, const std::string &, std::string &why) override
    {
        why = running.count(program) ? "" : "cannot open shared object file";
        return why.empty();
    }

    // A complete Wonderful + BlocksDS at `wonderful`, with MSYS2 around it on Windows.
    void install(const std::string &wonderful, const std::string &msys2 = "")
    {
        const std::string exe = msys2.empty() ? "" : ".exe";
        if (!msys2.empty())
            files.insert({msys2 + "/usr/bin/bash.exe", msys2 + "/usr/bin/make.exe"});
        const std::string gcc = wonderful + "/toolchain/gcc-arm-none-eabi/bin/arm-none-eabi-gcc" + exe;
        files.insert(gcc);
        running.insert(gcc);
        const std::string core = wonderful + "/thirdparty/blocksds/core";
        files.insert({core + "/libs/libnds/lib/libnds9.a", core + "/tools/ndstool/ndstool" + exe, core + "/version.txt"});
    }
};

ToolchainSearch windowsSearch()
{
    ToolchainSearch s;
    s.host = BuildHost::Windows;
    s.msys2Installs = {"C:/msys64"};
    s.engineFolder = "D:/duality";
    return s;
}

} // namespace

TEST(toolchain_finder_prefers_the_users_install_to_the_bundled_one)
{
    FakeProbe probe;
    probe.install("C:/msys64/opt/wonderful", "C:/msys64");
    probe.install("D:/duality/toolchain/msys64/opt/wonderful", "D:/duality/toolchain/msys64");
    const ToolchainReport r = findToolchain(windowsSearch(), probe);
    CHECK(r.chosen() != nullptr);
    CHECK(r.chosen()->source == ToolchainSource::StandardInstall);
    CHECK(r.chosen()->paths.blocksds == "C:/msys64/opt/wonderful/thirdparty/blocksds/core");
    CHECK(r.chosen()->blocksdsVersion == "v2.0.1");
    CHECK(r.tried.size() == 1);
}

TEST(toolchain_finder_falls_back_to_the_bundled_one_and_says_why)
{
    FakeProbe probe;
    probe.files.insert({"C:/msys64/usr/bin/bash.exe", "C:/msys64/usr/bin/make.exe"}); // MSYS2 without Wonderful
    probe.install("D:/duality/toolchain/msys64/opt/wonderful", "D:/duality/toolchain/msys64");
    const ToolchainReport r = findToolchain(windowsSearch(), probe);
    CHECK(r.chosen() && r.chosen()->source == ToolchainSource::Bundled);
    CHECK(r.tried.size() == 2);
    CHECK(r.tried[0].problem == "no ARM GCC in C:/msys64/opt/wonderful");
}

TEST(toolchain_finder_settings_come_first_and_empty_ones_are_filled_in)
{
    FakeProbe probe;
    probe.install("C:/msys64/opt/wonderful", "C:/msys64");
    probe.install("E:/tools/msys2/opt/wonderful", "E:/tools/msys2");
    ToolchainSearch s = windowsSearch();
    s.settings.msys2 = "E:\\tools\\msys2\\";
    const ToolchainReport r = findToolchain(s, probe);
    CHECK(r.chosen() && r.chosen()->source == ToolchainSource::Settings);
    CHECK(r.chosen()->paths.wonderful == "E:/tools/msys2/opt/wonderful");
}

TEST(toolchain_finder_reads_msys_paths_from_the_environment)
{
    FakeProbe probe;
    probe.install("C:/msys64/opt/wonderful", "C:/msys64");
    ToolchainSearch s = windowsSearch();
    s.environmentWonderful = "/opt/wonderful";
    const ToolchainReport r = findToolchain(s, probe);
    CHECK(r.chosen() && r.chosen()->source == ToolchainSource::Environment);
    CHECK(r.chosen()->paths.wonderful == "C:/msys64/opt/wonderful");
    CHECK(r.tried.size() == 1); // the usual place is the same folders, not tried twice
}

TEST(toolchain_finder_needs_arm_gcc_to_run_not_only_to_exist)
{
    // A Linux install whose folder moved: the binaries still name the old one.
    FakeProbe probe;
    probe.install("/home/x/duality/toolchain/wonderful");
    probe.running.clear();
    ToolchainSearch s;
    s.host = BuildHost::Posix;
    s.engineFolder = "/home/x/duality";
    const ToolchainReport r = findToolchain(s, probe);
    CHECK(r.chosen() == nullptr);
    CHECK(r.tried.size() == 2); // /opt/wonderful, then toolchain/
    CHECK(r.tried[1].problem ==
          "ARM GCC in /home/x/duality/toolchain/wonderful doesn't run: cannot open shared object file");
    CHECK(noToolchainMessage(r).find("Edit > Editor settings, Paths") != std::string::npos);
}

TEST(toolchain_finder_posix_uses_opt_blocksds_before_wonderfuls)
{
    FakeProbe probe;
    probe.install("/opt/wonderful");
    probe.files.insert({"/opt/blocksds/core/libs/libnds/lib/libnds9.a", "/opt/blocksds/core/tools/ndstool/ndstool"});
    ToolchainSearch s;
    s.host = BuildHost::Posix;
    s.engineFolder = "/e";
    const ToolchainReport r = findToolchain(s, probe);
    CHECK(r.chosen() && r.chosen()->paths.blocksds == "/opt/blocksds/core");
}

TEST(toolchain_environment_names_folders_as_msys2_reads_them)
{
    const EnvironmentChanges user =
        toolchainEnvironment({"C:/msys64", "C:/msys64/opt/wonderful", "D:/blocksds/core"}, "D:/duality",
                             BuildHost::Windows);
    CHECK(user.size() == 3);
    CHECK(user[0].name == "DL_MSYS2" && user[0].value == "C:\\msys64");
    CHECK(user[1].name == "WONDERFUL_TOOLCHAIN" && user[1].value == "/opt/wonderful");
    CHECK(user[2].name == "BLOCKSDS" && user[2].value == "/d/blocksds/core");

    // The bundled MSYS2 keeps its home inside its folder.
    const EnvironmentChanges bundled = toolchainEnvironment(
        {"D:/duality/toolchain/msys64", "D:/duality/toolchain/msys64/opt/wonderful", ""}, "D:/duality",
        BuildHost::Windows);
    CHECK(bundled.back().name == "HOME" && !bundled.back().value);

    CHECK(toolchainEnvironment({}, "D:/duality", BuildHost::Windows).empty());
}

TEST(toolchain_folder_with_a_space_is_reported)
{
    CHECK(folderSpaceProblem("The game", "C:/games/walker").empty());
    CHECK(!folderSpaceProblem("duality", "C:/Users/First Last/Downloads/duality").empty());
}

TEST(toolchain_version_differing_from_the_lock_is_warned_about)
{
    FakeProbe probe;
    probe.install("C:/msys64/opt/wonderful", "C:/msys64");
    const std::string lock = "D:/duality/toolchain/toolchain.lock";
    probe.contents[lock] = "# comment\narchive msys2-base abc\nblocksds v2.0.1\npackage msys2 make 4.4 -\n";
    CHECK(lockedBlocksdsVersion(probe.contents[lock]) == "v2.0.1");
    CHECK(versionWarning(findToolchain(windowsSearch(), probe)).empty());

    probe.contents[lock] = "blocksds v2.1.0\n";
    const std::string warning = versionWarning(findToolchain(windowsSearch(), probe));
    CHECK(warning.find("v2.0.1") != std::string::npos && warning.find("v2.1.0") != std::string::npos);

    probe.contents.erase(lock); // a release without the toolchain: nothing to compare with
    CHECK(versionWarning(findToolchain(windowsSearch(), probe)).empty());
}

TEST(toolchain_finder_sees_a_full_zip_whose_packages_are_not_installed_yet)
{
    FakeProbe probe;
    ToolchainSearch s;
    s.host = BuildHost::Posix;
    s.engineFolder = "/e";
    // A slim zip: no lock, nothing to install.
    ToolchainReport r = findToolchain(s, probe);
    CHECK(!r.bundledInstallable && !r.bundledInstalled);

    const std::string lock = "/e/toolchain/toolchain.lock";
    probe.contents[lock] = "blocksds v2.0.2\narchive wf-bootstrap-x86_64.tar.gz 1234\npackage wonderful a 1 5678\n";
    CHECK(lockedBootstrap(probe.contents[lock]) == "wf-bootstrap-x86_64.tar.gz");
    CHECK(lockedBootstrap("blocksds v2.0.2\n").empty());
    CHECK(!findToolchain(s, probe).bundledInstallable); // the lock, but not the archive it names

    probe.files.insert({lock, "/e/toolchain/packages/wf-bootstrap-x86_64.tar.gz"});
    r = findToolchain(s, probe);
    CHECK(r.bundledInstallable && !r.bundledInstalled && !r.chosen());

    // Installed but broken (moved, or a failed install): the message names Reinstall.
    probe.files.insert("/e/toolchain/wonderful/bin/wf-pacman");
    r = findToolchain(s, probe);
    CHECK(r.bundledInstalled && !r.chosen());
    CHECK(noToolchainMessage(r).find("Reinstall toolchain") != std::string::npos);

    probe.install("/e/toolchain/wonderful");
    r = findToolchain(s, probe);
    CHECK(r.chosen() && r.chosen()->source == ToolchainSource::Bundled);

    s.host = BuildHost::Windows; // Windows' full zip carries an installed MSYS2 instead
    s.msys2Installs = {"C:/msys64"};
    CHECK(!findToolchain(s, probe).bundledInstallable);
}
