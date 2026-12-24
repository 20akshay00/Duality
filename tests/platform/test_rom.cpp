// A game's own files in the ROM (platform/rom.h): reading part of a file, its size, listing a folder.

#include "duality/platform/rom.h"
#include "tests/check.h"
#include "tests/host_platform.h"

#include <string>
#include <vector>

namespace {
void fillRom()
{
    host_platform::gameFiles() = {{"letters/a.txt", {1, 2, 3, 4, 5}}, {"letters/old/b.txt", {6}}, {"empty.bin", {}}};
}
} // namespace

TEST(rom_read_takes_part_of_a_file_from_an_offset)
{
    fillRom();
    uint8_t out[8] = {};
    CHECK(rom::read("letters/a.txt", 1, out, 2) == 2);
    CHECK(out[0] == 2 && out[1] == 3 && out[2] == 0);
    CHECK(rom::read("letters/a.txt", 3, out, 8) == 2); // fewer near the end
    CHECK(rom::read("letters/a.txt", 9, out, 8) == 0); // past it
    CHECK(rom::read("letters/missing.txt", 0, out, 8) == -1);
    host_platform::gameFiles() = {};
}

TEST(rom_size_tells_an_empty_file_from_a_missing_one)
{
    fillRom();
    CHECK(rom::size("letters/a.txt") == 5);
    CHECK(rom::size("empty.bin") == 0);
    CHECK(rom::size("letters") == -1);
    CHECK(rom::size("missing.bin") == -1);
    host_platform::gameFiles() = {};
}

TEST(rom_list_folder_gives_files_and_folders_once)
{
    fillRom();
    std::vector<std::string> names;
    auto add = [&](const char *name, bool isFolder) { names.push_back(std::string(name) + (isFolder ? "/" : "")); };
    CHECK(rom::listFolder("letters", add));
    CHECK(names == (std::vector<std::string>{"a.txt", "old/"}));
    names.clear();
    CHECK(rom::listFolder("", add));
    CHECK(names == (std::vector<std::string>{"empty.bin", "letters/"}));
    CHECK(!rom::listFolder("maps", add));
    host_platform::gameFiles() = {};
}
