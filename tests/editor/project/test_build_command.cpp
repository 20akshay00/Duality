// Tests for the game build's command line (editor/project/builds/build_command.h): the engine's
// folder reaches make as DUALITY, in the form each system's make reads.

#include "editor/project/builds/build_command.h"
#include "tests/check.h"

TEST(build_command_msys_path_drops_the_drive_colon)
{
    CHECK(msysPath("C:/Users/x/duality") == "/c/Users/x/duality");
    CHECK(msysPath("d:/games") == "/d/games");
    CHECK(msysPath("/home/x/duality") == "/home/x/duality");
    CHECK(msysPath("") == "");
}

TEST(build_command_passes_the_engine_folder)
{
    const auto posix = gameBuildCommand("/home/x/duality", {"pc"}, BuildHost::Posix);
    CHECK(posix == std::vector<std::string>({"make", "pc", "DUALITY=/home/x/duality"}));

    const auto windows = gameBuildCommand("C:/dev/duality", {"registry"}, BuildHost::Windows);
    CHECK(windows == std::vector<std::string>({"cmd.exe", "/c", "C:\\dev\\duality\\tools\\build.cmd", "registry",
                                               "DUALITY=/c/dev/duality"}));

    const auto rom = gameBuildCommand("/e", {}, BuildHost::Posix);
    CHECK(rom == std::vector<std::string>({"make", "DUALITY=/e"}));
}
