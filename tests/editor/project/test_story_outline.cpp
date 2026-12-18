// The Story panel's outline of a story: its variables with their kinds and the knots it can start
// from, read from inklecate's JSON.

#include "editor/project/stories/story_outline.h"
#include "tests/check.h"

#include <fstream>
#include <sstream>

namespace {

// inklecate's output for: VAR gold = 3 / VAR met = false / VAR name = "Ada" / a choice / a gather /
// === shop === with a stitch = back.
const char *SHOP_JSON =
    R"({"inkVersion":21,"root":[["^Hello. ","#","^speaker: ada","/#","\n","ev","str","^Hi","/str","/ev",)"
    R"({"*":"0.c-0","flg":20},{"c-0":["^ ",{"->":"shop"},"\n",{"->":"0.g-0"},{"#f":5}],"g-0":["end",null]}],)"
    R"("done",{"shop":["^Wares.","\n",{"back":["^x","\n","end",null]}],"global decl":["ev",3,{"VAR=":"gold"},)"
    R"(false,{"VAR=":"met"},"str","^Ada","/str",{"VAR=":"name"},"/ev","end",null]}],"listDefs":{}})";

} // namespace

TEST(story_outline_reads_variables_and_knots)
{
    std::string error;
    const auto outline = readStoryOutline(SHOP_JSON, error);
    CHECK(outline.has_value());
    CHECK(outline->variables.size() == 3);
    CHECK(outline->variables[0].name == "gold" && outline->variables[0].kind == StoryVariable::Kind::Int);
    CHECK(outline->variables[1].name == "met" && outline->variables[1].kind == StoryVariable::Kind::Bool);
    CHECK(outline->variables[2].name == "name" && outline->variables[2].kind == StoryVariable::Kind::String);
    CHECK(outline->knots == (std::vector<std::string>{"shop", "shop.back"}));
}

TEST(story_outline_keeps_the_story_order)
{
    std::ifstream file("tests/data/dialogue/familiar.ink.json");
    std::stringstream text;
    text << file.rdbuf();
    std::string error;
    const auto outline = readStoryOutline(text.str(), error);
    CHECK(outline.has_value());
    CHECK(outline->knots == (std::vector<std::string>{"tower", "errand", "cellar"}));
    CHECK(outline->variables.size() == 3 && outline->variables[0].name == "trust" &&
          outline->variables[1].name == "has_lantern" && outline->variables[2].name == "visits");
}

TEST(story_outline_refuses_other_files)
{
    std::string error;
    CHECK(!readStoryOutline("{\"scene\": 1}", error) && !error.empty());
    CHECK(!readStoryOutline("not json", error));
}
