// Story sources (asset_pipeline/stories/story_sources.h, F10b, F15): the engine's functions declared
// at a story's end where it and its parts don't declare them, its lines keeping their numbers, and the
// item and flag names ink writes checked against data/items.json and data/flags.json.

#include "duality/asset_pipeline/stories/story_sources.h"
#include "tests/check.h"

#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace {

void writeFile(const fs::path &path, const std::string &text)
{
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << text;
}

std::string readFile(const fs::path &path)
{
    std::ifstream in(path, std::ios::binary);
    std::ostringstream s;
    s << in.rdbuf();
    return s.str();
}

} // namespace

TEST(story_sources_read_includes_externals_and_table_calls)
{
    const std::string ink = "INCLUDE parts/shop.ink\n"
                            "EXTERNAL give_item(item, count)\n"
                            "// give_item(\"commented\", 1)\n"
                            "~ temp n = give_item(\"potion\", 2) + item_count( \"coin\" )\n"
                            "/* has_item(\"hidden\")\n"
                            "*/ {has_item(\"old_key\"): yes}\n"
                            "~ give_item(name, 1)\n"
                            "~ regive_item(\"no\", 1)\n"
                            "~ set_flag(\"boss_beaten\", true)\n";
    CHECK(inkIncludes(ink) == std::vector<std::string>{"parts/shop.ink"});
    CHECK(inkExternals(ink) == std::set<std::string>{"give_item"});
    const std::vector<InkTableCall> calls = inkTableCalls(ink);
    CHECK(calls.size() == 4);
    CHECK(calls[0].line == 4 && calls[0].function == "item_count" && calls[0].id == "coin" && calls[0].table == "items");
    CHECK(calls[1].line == 4 && calls[1].function == "give_item" && calls[1].id == "potion");
    CHECK(calls[2].line == 6 && calls[2].function == "has_item" && calls[2].id == "old_key");
    CHECK(calls[3].line == 9 && calls[3].function == "set_flag" && calls[3].id == "boss_beaten" && calls[3].table == "flags");
}

TEST(story_sources_add_only_missing_declarations_at_the_end)
{
    const std::string story = "Hello.\n-> END";
    const std::string all = withEngineExternals(story, {});
    CHECK(all.rfind("Hello.\n-> END\n", 0) == 0); // the writer's lines unchanged
    CHECK(all.find("EXTERNAL has_item(item)\n") != std::string::npos);
    CHECK(all.find("EXTERNAL take_item(item, count)\n") != std::string::npos);
    CHECK(all.find("EXTERNAL add_flag(flag, amount)\n") != std::string::npos);
    const std::string some = withEngineExternals(story, {"give_item", "has_item"});
    CHECK(some.find("give_item") == std::string::npos && some.find("EXTERNAL item_count(item)") != std::string::npos);
    CHECK(withEngineExternals(story, {"has_item", "item_count", "give_item", "take_item", "get_flag", "set_flag",
                                      "add_flag"}) == story);
    // A comment left open would hide the declarations.
    const std::string open = withEngineExternals("Hi.\n/* note", {});
    CHECK(open.find("/* note\n*/\n") != std::string::npos);
}

TEST(story_sources_copy_the_folder_and_check_item_and_flag_names)
{
    const fs::path root = fs::temp_directory_path() / "dl_story_sources";
    fs::remove_all(root);
    writeFile(root / "dialogue/intro.ink",
              "INCLUDE parts/shop.ink\n~ give_item(\"potion\", 1)\n~ set_flag(\"met_smith\", 1)\n-> shop\n");
    writeFile(root / "dialogue/parts/shop.ink",
              "EXTERNAL give_item(item, count)\n=== shop\n{has_item(\"gold_key\"): Open.}\n"
              "{get_flag(\"smith_angry\"): Go away.}\n-> END\n");
    writeFile(root / "data/items.json", "{ \"rows\": { \"potion\": {} } }\n");
    writeFile(root / "data/flags.json", "{ \"rows\": { \"met_smith\": {} } }\n");
    writeFile(root / "out/stale.ink", "left from before");
    const std::vector<StorySourceProblem> problems = prepareStorySources(
        (root / "dialogue").generic_string(), (root / "out").generic_string(), (root / "data").generic_string());
    CHECK(problems.size() == 2);
    CHECK(problems[0].text() == "ERROR: 'parts/shop.ink' line 3: has_item(\"gold_key\"): data/items.json has no item 'gold_key'");
    CHECK(problems[1].text() ==
          "ERROR: 'parts/shop.ink' line 4: get_flag(\"smith_angry\"): data/flags.json has no flag 'smith_angry'");
    CHECK(!fs::exists(root / "out/stale.ink"));
    CHECK(readFile(root / "out/parts/shop.ink") == readFile(root / "dialogue/parts/shop.ink")); // a part: as written
    const std::string intro = readFile(root / "out/intro.ink");
    CHECK(intro.find("EXTERNAL has_item(item)") != std::string::npos);
    CHECK(intro.find("EXTERNAL give_item") == std::string::npos); // its part declares it
    CHECK(intro.find("EXTERNAL set_flag(flag, value)") != std::string::npos);
    // No data folder: every literal item and flag name is a problem.
    CHECK(prepareStorySources((root / "dialogue").generic_string(), (root / "out").generic_string(), "").size() == 4);
    fs::remove_all(root);
}
