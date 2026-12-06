// Card files (save/card.h): reading part of any file by its path from the card's root, and
// listing a folder's files and folders.

#include "duality/save/card.h"
#include "tests/check.h"
#include "tests/host_platform.h"

#include <string>
#include <vector>

namespace {
void fillCard()
{
    host_platform::Card &c = host_platform::card();
    c = {};
    c.files["roms/nds/RPG/a.nds"] = {1, 2, 3, 4, 5};
    c.files["roms/nds/RPG/b.nds"] = {9};
    c.files["roms/nds/RPG/saves/a.sav"] = {0};
    c.files["roms/gba/c.gba"] = {7};
    c.files["boot.nds"] = {8};
}

std::vector<std::string> listing(const char *path, bool *found = nullptr)
{
    std::vector<std::string> names;
    const bool ok = card::listFolder(path, [&](const char *name, bool isFolder) {
        names.push_back(std::string(name) + (isFolder ? "/" : ""));
    });
    if (found)
        *found = ok;
    return names;
}
} // namespace

TEST(card_read_takes_part_of_a_file_from_an_offset)
{
    fillCard();
    uint8_t out[8] = {};
    CHECK(card::read("roms/nds/RPG/a.nds", 1, out, 2) == 2);
    CHECK(out[0] == 2 && out[1] == 3);
    CHECK(card::read("roms/nds/RPG/a.nds", 3, out, 8) == 2); // fewer near the end
    CHECK(card::read("roms/nds/RPG/a.nds", 9, out, 8) == 0); // past it
    CHECK(card::read("roms/nds/RPG/missing.nds", 0, out, 8) == -1);
}

TEST(card_list_folder_gives_files_and_folders_once)
{
    fillCard();
    bool found = false;
    CHECK(listing("roms/nds/RPG", &found) == (std::vector<std::string>{"a.nds", "b.nds", "saves/"}));
    CHECK(found);
    CHECK(listing("") == (std::vector<std::string>{"boot.nds", "roms/"}));
    CHECK(listing("roms") == (std::vector<std::string>{"gba/", "nds/"}));
    listing("roms/snes", &found);
    CHECK(!found);
}

TEST(card_root_names_the_drive_or_nothing)
{
    fillCard();
    CHECK(std::string(card::root()) == "sd:/");
    host_platform::card().present = false;
    CHECK(std::string(card::root()).empty());
    host_platform::card() = {};
}

TEST(card_without_a_card_fails)
{
    fillCard();
    host_platform::card().present = false;
    uint8_t out[1];
    bool found = true;
    CHECK(card::read("boot.nds", 0, out, 1) == -1);
    CHECK(listing("", &found).empty() && !found);
    host_platform::card() = {};
}

TEST(card_write_replaces_a_whole_file)
{
    fillCard();
    const uint8_t text[] = {'a', '=', '1'};
    CHECK(card::write("roms/nds/RPG/a.nds", text, 3)); // replaces: no old bytes left over
    uint8_t out[8] = {};
    CHECK(card::read("roms/nds/RPG/a.nds", 0, out, 8) == 3);
    CHECK(out[0] == 'a' && out[2] == '1');
    CHECK(card::write("new.ini", text, 3)); // creates
    CHECK(card::read("new.ini", 0, out, 8) == 3);
    host_platform::card() = {};
}

TEST(card_write_that_fails_says_so)
{
    fillCard();
    host_platform::card().failWrites = true;
    const uint8_t text[] = {'x'};
    CHECK(!card::write("boot.nds", text, 1));
    host_platform::card().present = false;
    host_platform::card().failWrites = false;
    CHECK(!card::write("boot.nds", text, 1));
    host_platform::card() = {};
}
