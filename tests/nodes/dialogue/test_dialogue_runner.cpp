// DialogueRunner and the stories the engine holds (docs/dialogue-plan.md, D3): lines, tags and
// choices as signals, a fetch spread over frames when its budget runs out, a story that survives
// a scene change, saves into a game's buffer, and the crash screen naming a full ink limit.

#include "duality/asset_pipeline/strings/string_table_builder.h"
#include "duality/core/hash.h"
#include "duality/flags/game_flags.h"
#include "duality/items/item_bag.h"
#include "duality/nodes/dialogue/dialogue_runner.h"
#include "duality/nodes/dialogue/story_functions.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/story/loaded_story.h"
#include "duality/translation/string_table.h"
#include "tests/check.h"
#include "tests/host_platform.h"

#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace {

// Puts a test story (compiled by tools/test.mk) where openRomFile finds it.
void provideStory(const char *name)
{
    std::ifstream file(std::string("build/tests/dialogue/") + name + ".bin", std::ios::binary);
    CHECK(file.good());
    host_platform::counters().romFiles[std::string("dialogue/") + name + ".bin"] =
        std::vector<uint8_t>(std::istreambuf_iterator<char>(file), {});
}

// Everything a runner emits, in order: "line:...", "tag:name=value", "choices:N", "ended".
struct Transcript : Node
{
    std::vector<std::string> events;
    void onLine(const char *text) { events.push_back(std::string("line:") + text); }
    void onTag(const char *name, const char *value) { events.push_back(std::string("tag:") + name + "=" + value); }
    void onChoices(int count) { events.push_back("choices:" + std::to_string(count)); }
    void onEnded() { events.push_back("ended"); }
    void listenTo(DialogueRunner &r)
    {
        r.lineShown.connect<&Transcript::onLine>(this);
        r.tagged.connect<&Transcript::onTag>(this);
        r.choicesOffered.connect<&Transcript::onChoices>(this);
        r.ended.connect<&Transcript::onEnded>(this);
    }
};

// A scene with one runner on `story`.
struct Scene
{
    Node root;
    DialogueRunner runner;
    Transcript transcript;
    SceneTree tree;
    explicit Scene(const char *story)
    {
        runner.story = story;
        root.addChild(runner);
        transcript.listenTo(runner);
        tree.setRoot(root);
    }
};

} // namespace

TEST(dialogue_runner_emits_lines_tags_and_choices)
{
    provideStory("familiar");
    {
        Scene s("familiar");
        s.runner.start("");
        CHECK((s.transcript.events ==
               std::vector<std::string>{"tag:speaker=narrator", "line:The tower is cold. A candle gutters on the desk."}));
        CHECK(std::string(s.runner.tag("speaker")) == "narrator");
        CHECK(s.runner.tag("portrait") == nullptr);
        s.transcript.events.clear();

        s.runner.advance();
        CHECK((s.transcript.events == std::vector<std::string>{"tag:speaker=wizard", "tag:portrait=neutral",
                                                               "line:Ah. You're the new familiar."}));
        CHECK(std::string(s.runner.line()) == "Ah. You're the new familiar.");
        s.transcript.events.clear();

        s.runner.advance(); // the last line before the choices: they are offered
        CHECK(s.transcript.events == std::vector<std::string>{"choices:2"});
        CHECK(std::string(s.runner.choiceText(0)) == "Bow politely.");
        s.runner.advance(); // nothing happens while choices wait
        s.tree.process();
        CHECK(s.transcript.events.size() == 1);

        s.runner.choose(0);
        CHECK(s.transcript.events.back() == "line:Manners! How rare.");
        CHECK(s.runner.getInt("trust") == 2);
        CHECK(s.runner.setInt("trust", 9));
        CHECK(s.runner.getInt("trust") == 9);
        CHECK(!s.runner.setInt("no_such_variable", 1));
        CHECK(s.runner.getInt("no_such_variable", -1) == -1);
        CHECK(!s.runner.getBool("has_lantern", true));
    }
    story::unload("familiar");
}

// With the clock running fast, a fetch stops when its budget is used and goes on in the next
// frames; the lines are the same, only later.
TEST(dialogue_runner_spreads_a_fetch_over_frames)
{
    provideStory("familiar");
    std::vector<std::string> whole;
    {
        Scene s("familiar");
        s.runner.start("");
        s.runner.advance();
        whole = s.transcript.events;
    }
    story::unload("familiar");

    host_platform::counters().ticksPerRead = DialogueRunner::FETCH_BUDGET_MICROS; // one slice a frame
    LoadedStory::stepsPerSlice = 1; // of one instruction
    {
        Scene s("familiar");
        s.runner.start("");
        int frames = 0;
        while (s.transcript.events.empty() && frames < 100)
        {
            s.tree.process();
            frames++;
        }
        CHECK(frames > 0); // the first line didn't arrive inside start()
        s.runner.advance(); // the first line arrived: fetch the second
        while (s.transcript.events.size() < whole.size() && frames < 200)
        {
            s.tree.process();
            frames++;
        }
        CHECK(s.transcript.events == whole);
    }
    host_platform::counters().ticksPerRead = 0;
    LoadedStory::stepsPerSlice = 32;
    story::unload("familiar");
}

// The engine holds the story: a runner in the next scene goes on where the last one stopped, with
// its variables, and the choices still on offer are offered again to the new scene.
TEST(dialogue_story_survives_a_scene_change)
{
    provideStory("familiar");
    {
        Scene first("familiar");
        first.runner.start("");
        first.runner.advance();
        first.runner.advance();
        CHECK(first.transcript.events.back() == "choices:2");
        first.runner.setInt("trust", 4);
    }
    CHECK(story::find("familiar") != nullptr);
    {
        Scene second("familiar");
        CHECK(second.runner.getInt("trust") == 4);
        second.tree.process();
        CHECK(second.transcript.events == std::vector<std::string>{"choices:2"});
        CHECK(std::string(second.runner.choiceText(0)) == "Bow politely.");

        // Only one runner per story in the tree.
        DialogueRunner another;
        another.story = "familiar";
        CHECK_PANICS(second.root.addChild(another));
    }
    story::unload("familiar");
    CHECK(story::find("familiar") == nullptr);
}

// A view in one screen's scene finds the runner in the other's by its story.
TEST(dialogue_runner_is_found_by_its_story_across_trees)
{
    provideStory("familiar");
    provideStory("markup");
    CHECK(DialogueRunner::playing("familiar") == nullptr);
    {
        Scene top("familiar");
        {
            Scene bottom("markup");
            CHECK(DialogueRunner::playing("familiar") == &top.runner);
            CHECK(DialogueRunner::playing("markup") == &bottom.runner);
            CHECK(DialogueRunner::playing("other") == nullptr);
        }
        CHECK(DialogueRunner::playing("markup") == nullptr);
        CHECK(DialogueRunner::playing("familiar") == &top.runner);
        top.runner.removeFromParent();
        CHECK(DialogueRunner::playing("familiar") == nullptr);
    }
    story::unload("familiar");
    story::unload("markup");
}

// A save goes into the game's buffer; restoring it puts the story back, choices and all.
TEST(dialogue_story_saves_into_a_buffer_and_restores)
{
    provideStory("familiar");
    {
        Scene s("familiar");
        s.runner.start("");
        s.runner.advance();
        s.runner.advance();
        uint8_t save[2048];
        const int used = s.runner.save(save, int(sizeof save));
        CHECK(used > 4 && used < int(sizeof save));
        CHECK_PANICS(s.runner.save(save, 32)); // too small: the crash screen gives the size needed

        s.runner.choose(1);
        s.runner.setInt("trust", 99);
        s.transcript.events.clear();

        CHECK(s.runner.restore(save, used));
        CHECK(s.runner.getInt("trust") == 0);
        CHECK(s.runner.choiceCount() == 2);
        s.tree.process();
        CHECK(s.transcript.events == std::vector<std::string>{"choices:2"});
        s.runner.choose(0);
        CHECK(s.transcript.events.back() == "line:Manners! How rare.");

        uint8_t junk[16] = {200, 0, 0, 0};
        CHECK(!s.runner.restore(junk, int(sizeof junk))); // says it is longer than it is
    }
    story::unload("familiar");
}

// inkcpp's own message for a full array doesn't say which; the crash screen adds the limits that
// are full. too_many_choices.ink offers 20 choices, past DL_INK_CHOICES (16).
TEST(dialogue_crash_screen_names_the_full_limit)
{
    provideStory("too_many_choices");
    std::string message;
    {
        Scene s("too_many_choices");
        try
        {
            s.runner.start("");
            for (int i = 0; i < 30; i++)
                s.runner.advance();
        }
        catch (const test::Panic &p)
        {
            message = p.message;
        }
    }
    CHECK(message.find("DL_INK_CHOICES (16) in too_many_choices") != std::string::npos);
    story::unload("too_many_choices");
}

// A runner whose story isn't there enters the tree quietly (the editor's preview has no story
// files) and stops the game, naming the file, only when it is used.
TEST(dialogue_runner_without_its_story_is_silent_until_used)
{
    Scene s("no_such_story");
    s.tree.process();
    CHECK(s.transcript.events.empty());
    CHECK(story::find("no_such_story") == nullptr);
    CHECK_PANICS(s.runner.advance());
}

TEST(dialogue_runner_plays_the_current_languages_story)
{
    provideStory("greeting");
    provideStory("greeting.fr");
    // A story is taken in the language asked for when it has that translation, else as written.
    LoadedStory *fr = story::load("greeting", "fr");
    CHECK(fr && std::string(fr->language()) == "fr");
    fr->start("");
    while (fr->phase() == LoadedStory::Phase::Fetching)
        fr->fetch(1000);
    CHECK(std::string(fr->line()) == "Bonjour, voyageur. Caf\xE9 ?"); // Latin-1, as the fonts index it
    CHECK(std::string(fr->tag("speaker")) == "\xC9lodie");             // tags too
    story::unload("greeting");

    LoadedStory *de = story::load("greeting", "de");
    CHECK(de && std::string(de->language()).empty());
    story::unload("greeting");

    // The runner asks for the current language (none here: no strings table).
    {
        Scene s("greeting");
        s.runner.start("");
        CHECK(s.transcript.events.back() == "line:Hello, traveller.");
    }
    story::unload("greeting");

    // With a strings table in French, the French story; after a change, reloadStory takes English.
    StringTable table;
    StringFiles files;
    std::vector<std::string> errors, warnings;
    CHECK(parseStringTable("key,en,fr\nHI,Hi,Salut\n", table, errors) && buildStringFiles(table, files, errors, warnings));
    host_platform::counters().romFiles["strings/languages.bin"] = files.languages;
    for (const auto &[code, bytes] : files.tables)
        host_platform::counters().romFiles["strings/" + code + ".bin"] = bytes;
    host_platform::console().settings.language = os::Language::French;
    os::init();
    translation::init();
    {
        Scene s("greeting");
        s.runner.start("");
        CHECK(s.transcript.events.back() == "line:Bonjour, voyageur. Caf\xE9 ?");
        translation::setLanguage("en");
        translation::applyLanguageChange();
        s.runner.reloadStory();
        s.runner.start("");
        CHECK(s.transcript.events.back() == "line:Hello, traveller.");
    }
    story::unload("greeting");
    host_platform::counters().romFiles.erase("strings/languages.bin");
    translation::reset();
}

namespace {

const ItemDef SATCHEL_ITEMS[] = {
    {"potion", core::hashName("potion"), "Potion", "", 0, 99, nullptr, 0},
    {"old_key", core::hashName("old_key"), "Old key", "", 0, 1, nullptr, 0},
};

} // namespace

// ink's item functions (F10b) on the bag the game names: a give happens once, even though ink runs
// a line past its end looking for glue; their arguments arrive in order; a restore binds them again.
TEST(dialogue_runner_item_functions_use_the_bag)
{
    items::setTable(SATCHEL_ITEMS, 2);
    provideStory("satchel");
    {
        ItemBag<4> bag;
        bag.add("potion", 1);
        Scene s("satchel");
        s.runner.useItemBag(bag);
        s.runner.start("");
        CHECK(s.transcript.events.back() == "line:Before: 1.");
        s.runner.advance();
        CHECK(s.transcript.events.back() == "line:Given 3, holding 4.");
        CHECK(bag.count("potion") == 4);
        s.runner.advance();
        CHECK(s.transcript.events.back() == "line:The door is locked.");

        uint8_t save[2048];
        const int used = s.runner.save(save, int(sizeof save));
        s.runner.advance(); // the choice
        s.runner.choose(0);
        CHECK(s.transcript.events.back() == "line:Took 4, holding 0.");
        CHECK(bag.count("potion") == 0);

        bag.add("potion", 2);
        bag.add("old_key");
        CHECK(s.runner.restore(save, used)); // a new ink runner: the functions are bound again
        s.runner.advance();
        s.runner.choose(0);
        CHECK(s.transcript.events.back() == "line:Took 2, holding 0.");
    }
    story::unload("satchel");
    items::setTable(nullptr, 0);
}

TEST(dialogue_story_item_functions_need_a_bag_and_known_items)
{
    items::setTable(SATCHEL_ITEMS, 1); // no old_key
    provideStory("satchel");
    {
        Scene s("satchel");
        CHECK_PANICS(s.runner.start("")); // no bag: the message names useItemBag
    }
    story::unload("satchel");
    {
        ItemBag<4> bag;
        Scene s("satchel");
        s.runner.useItemBag(bag);
        s.runner.start("");
        s.runner.advance();
        CHECK_PANICS(s.runner.advance()); // has_item("old_key"): not in the items table
    }
    story::unload("satchel");
    items::setTable(nullptr, 0);
}

namespace {

const FlagDef STORY_FLAGS[] = {
    {"boss_beaten", core::hashName("boss_beaten"), 0},
    {"smith_visits", core::hashName("smith_visits"), 1},
};

} // namespace

// ink's flag functions (F15) on the game's one set of flags: a story reads what C++ set, C++ reads
// what the story set; without useGameFlags, or with a flag the table lacks, the game stops.
TEST(dialogue_runner_flag_functions_use_the_game_flags)
{
    flags::setTable(STORY_FLAGS, 2);
    provideStory("flags");
    {
        Scene s("flags");
        CHECK_PANICS(s.runner.start("")); // no flags named: the message names useGameFlags
    }
    story::unload("flags");
    {
        GameFlags<4> progress;
        DialogueRunner::useGameFlags(progress);
        Scene s("flags");
        s.runner.start("");
        CHECK(s.transcript.events.back() == "line:The boss waits.");
        s.runner.advance();
        CHECK(s.transcript.events.back() == "line:Visits: 3.");
        CHECK(progress.isSet("boss_beaten") && progress.get("smith_visits") == 3);
        s.runner.advance();
        CHECK(s.transcript.events.back() == "line:Now it is gone.");
    }
    story::unload("flags");
    {
        GameFlags<4> progress;
        progress.set("boss_beaten");
        DialogueRunner::useGameFlags(progress);
        Scene s("flags");
        s.runner.start("");
        CHECK(s.transcript.events.back() == "line:The boss is gone.");
        flags::setTable(STORY_FLAGS + 1, 1); // boss_beaten gone from the table
        CHECK_PANICS(s.runner.advance());
        flags::setTable(STORY_FLAGS, 2);
    }
    story::unload("flags");
    useGameFlags(nullptr);
    flags::setTable(nullptr, 0);
}
