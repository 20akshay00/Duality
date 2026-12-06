// Tests for the emulators Play can use (editor/project/builds/emulator_command.h): the command line
// built from the arguments, the choice by name, and the names the list accepts.

#include "editor/project/builds/emulator_command.h"
#include "tests/check.h"

using Words = std::vector<std::string>;

TEST(emulator_command_default_arguments_pass_only_the_rom)
{
    CHECK(emulatorCommand({"melonDS", "C:/e/melonDS.exe", ""}, "C:/g/game.nds") ==
          Words({"C:/e/melonDS.exe", "C:/g/game.nds"}));
}

TEST(emulator_command_replaces_rom_and_keeps_flags_in_order)
{
    CHECK(emulatorCommand({"x", "emu", "--fullscreen -f {rom} --mute"}, "a.nds") ==
          Words({"emu", "--fullscreen", "-f", "a.nds", "--mute"}));
    CHECK(emulatorCommand({"x", "emu", "--load={rom}"}, "a.nds") == Words({"emu", "--load=a.nds"}));
}

TEST(emulator_command_quotes_keep_spaces_together)
{
    // A ROM path with spaces stays one word whether or not it is quoted: it is replaced after splitting.
    CHECK(emulatorCommand({"x", "emu", "{rom}"}, "My Games/a.nds") == Words({"emu", "My Games/a.nds"}));
    CHECK(emulatorCommand({"x", "emu", "--title \"two words\"  {rom}"}, "a.nds") ==
          Words({"emu", "--title", "two words", "a.nds"}));
    CHECK(emulatorCommand({"x", "emu", "\"\" {rom}"}, "a.nds") == Words({"emu", "", "a.nds"}));
}

TEST(emulator_command_find_falls_back_to_the_first)
{
    const std::vector<EmulatorEntry> list = {{"melonDS", "m", ""}, {"DeSmuME", "d", ""}};
    CHECK(findEmulator(list, "DeSmuME") == &list[1]);
    CHECK(findEmulator(list, "removed") == &list[0]);
    CHECK(findEmulator({}, "melonDS") == nullptr);
}

TEST(emulator_command_names_must_be_present_and_unique)
{
    const std::vector<EmulatorEntry> list = {{"melonDS", "m", ""}, {"DeSmuME", "d", ""}};
    CHECK(emulatorNameProblem(list, 1, "no$gba") == "");
    CHECK(emulatorNameProblem(list, 1, "DeSmuME") == ""); // its own name
    CHECK(emulatorNameProblem(list, 1, "melonDS") != "");
    CHECK(emulatorNameProblem(list, 0, "  ") != "");
}
