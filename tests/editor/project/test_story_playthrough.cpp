// The Story panel's play-through: lines and tags up to the choices, a choice, a step back that
// puts the story and its variables back, starting at a knot, and errors that don't stop the editor.

#include "duality/nodes/dialogue/story_functions.h"
#include "editor/project/stories/registered_flag_table.h"
#include "editor/project/stories/registered_item_table.h"
#include "editor/project/stories/story_playthrough.h"
#include "tests/check.h"

#include <filesystem>
#include <fstream>
#include <iterator>

namespace {

// tests/data/dialogue/familiar.ink, compiled by tools/test.mk.
std::vector<uint8_t> familiar()
{
    std::ifstream file("build/tests/dialogue/familiar.bin", std::ios::binary);
    CHECK(file.good());
    return std::vector<uint8_t>(std::istreambuf_iterator<char>(file), {});
}

const StoryVariable TRUST{"trust", StoryVariable::Kind::Int};
const StoryVariable LANTERN{"has_lantern", StoryVariable::Kind::Bool};

} // namespace

TEST(story_playthrough_plays_to_the_choices)
{
    StoryPlaythrough play;
    play.load("familiar", familiar(), "");
    CHECK(play.error().empty());
    CHECK(play.transcript().size() == 2);
    CHECK(play.transcript()[0].text == "The tower is cold. A candle gutters on the desk.");
    CHECK(play.transcript()[0].tags.size() == 1);
    CHECK(play.transcript()[1].tags.size() == 2);
    CHECK(play.choices() == (std::vector<std::string>{"Bow politely.", "Hiss at him."}));
    CHECK(!play.canStepBack());
}

TEST(story_playthrough_steps_back_to_before_a_choice)
{
    StoryPlaythrough play;
    play.load("familiar", familiar(), "");
    play.choose(0);
    CHECK(play.transcript()[2].chosen && play.transcript()[2].text == "Bow politely.");
    CHECK(play.valueText(TRUST) == "2");
    CHECK(play.choices().size() == 4);
    CHECK(play.setValue(TRUST, "7") && play.valueText(TRUST) == "7");

    play.stepBack();
    CHECK(play.transcript().size() == 2);
    CHECK(play.choices().size() == 2);
    CHECK(play.valueText(TRUST) == "0");
    CHECK(!play.canStepBack());
}

TEST(story_playthrough_starts_at_a_knot)
{
    StoryPlaythrough play;
    play.load("familiar", familiar(), "cellar");
    CHECK(play.ended() && play.error().empty());
    CHECK(play.transcript().size() == 2);
    CHECK(play.transcript()[0].text == "The cellar smells of damp stone and old spells.");

    play.restart("nowhere");
    CHECK(play.error().find("nowhere") != std::string::npos && play.transcript().empty());
}

TEST(story_playthrough_checks_values_it_sets)
{
    StoryPlaythrough play;
    play.load("familiar", familiar(), "");
    CHECK(!play.setValue(TRUST, "lots"));
    CHECK(!play.setValue(LANTERN, "maybe"));
    CHECK(play.setValue(LANTERN, "true") && play.valueText(LANTERN) == "true");
    CHECK(!play.setValue({"nobody", StoryVariable::Kind::Int}, "1"));
    const std::vector<StoryPlaythrough::LimitRow> limits = play.limits();
    CHECK(!limits.empty());
    for (const StoryPlaythrough::LimitRow &l : limits)
        CHECK(l.peak >= l.now && l.capacity > 0);
}

namespace {

// tests/data/dialogue/satchel.ink, which gives and takes potions (F10b).
std::vector<uint8_t> satchel()
{
    std::ifstream file("build/tests/dialogue/satchel.bin", std::ios::binary);
    CHECK(file.good());
    return std::vector<uint8_t>(std::istreambuf_iterator<char>(file), {});
}

// tests/data/dialogue/flags.ink, which reads and sets flags (F15).
std::vector<uint8_t> flagStory()
{
    std::ifstream file("build/tests/dialogue/flags.bin", std::ios::binary);
    CHECK(file.good());
    return std::vector<uint8_t>(std::istreambuf_iterator<char>(file), {});
}

} // namespace

// The scratch bag: the story's gives land in it, Restart keeps it, Step back undoes a take, and
// the table comes from the game's data/items.json.
TEST(story_playthrough_scratch_bag)
{
    const std::filesystem::path itemsPath = std::filesystem::temp_directory_path() / "dl_playthrough_items.json";
    std::ofstream(itemsPath, std::ios::binary) << "{ \"columns\": { \"max\": \"int\" },\n"
                                                  "  \"rows\": { \"potion\": { \"max\": 99 }, \"old_key\": { \"max\": 1 } } }\n";
    RegisteredItemTable table;
    CHECK(table.load(itemsPath.generic_string()).empty());
    CHECK(items::kindCount() == 2);
    const ItemDef &potion = *items::find("potion");
    const ItemDef &key = *items::find("old_key");

    StoryPlaythrough play;
    play.load("satchel", satchel(), "");
    CHECK(play.error().empty());
    CHECK(play.itemCount(potion) == 3);
    CHECK(play.transcript().back().text == "The door is locked.");

    play.setItemCount(key, 1);
    play.restart(""); // the bag stays: the potions given again, the key opens the door
    CHECK(play.itemCount(potion) == 6);
    CHECK(play.transcript().back().text == "The door opens.");

    play.choose(0);
    CHECK(play.transcript().back().text == "Took 5, holding 1.");
    play.stepBack();
    CHECK(play.itemCount(potion) == 6);
    play.emptyBag();
    CHECK(play.itemCount(potion) == 0 && play.itemCount(key) == 0);
    std::filesystem::remove(itemsPath);
}

// The scratch flags (F15): the story's sets land in them, Restart keeps them, and the table and its
// starts come from the game's data/flags.json.
TEST(story_playthrough_scratch_flags)
{
    const std::filesystem::path flagsPath = std::filesystem::temp_directory_path() / "dl_playthrough_flags.json";
    std::ofstream(flagsPath, std::ios::binary) << "{ \"columns\": { \"start\": \"int\" },\n"
                                                  "  \"rows\": { \"boss_beaten\": {}, \"smith_visits\": { \"start\": 1 } } }\n";
    RegisteredFlagTable table;
    CHECK(table.load(flagsPath.generic_string()).empty());
    CHECK(flags::count() == 2);
    const FlagDef &beaten = *flags::find("boss_beaten");
    const FlagDef &visits = *flags::find("smith_visits");
    {
        StoryPlaythrough play;
        play.load("flags", flagStory(), "");
        CHECK(play.error().empty() && play.ended());
        CHECK(play.transcript().front().text == "The boss waits.");
        CHECK(play.transcript()[1].text == "Visits: 3.");
        CHECK(play.flagValue(beaten) == 1 && play.flagValue(visits) == 3);

        play.restart(""); // the flags stay
        CHECK(play.transcript().front().text == "The boss is gone." && play.flagValue(visits) == 5);
        play.resetFlags();
        play.setFlagValue(visits, 10);
        play.restart("");
        CHECK(play.transcript().front().text == "The boss waits." && play.flagValue(visits) == 12);
    }
    CHECK(gameFlags() == nullptr); // the play-through's flags left with it
    std::filesystem::remove(flagsPath);
}
