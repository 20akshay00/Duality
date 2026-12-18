// Tests for view templates (editor/project/game_folder/view_templates.h): duality's own dialogue
// templates list only files they have, a copy never overwrites the game's files, and a list that
// names a missing file or a path outside its folder is refused.

#include "editor/project/game_folder/view_templates.h"
#include "tests/check.h"

#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace {

void write(const fs::path &p, const std::string &text)
{
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary) << text;
}

std::string read(const fs::path &p)
{
    std::ifstream in(p, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

fs::path freshFolder(const char *name)
{
    const fs::path base = fs::temp_directory_path() / name;
    fs::remove_all(base);
    fs::create_directories(base);
    return base;
}

} // namespace

TEST(view_templates_dialogue_lists_its_views)
{
    std::string error;
    const std::vector<ViewTemplate> views = readViewTemplates("templates/dialogue", error);
    CHECK(error.empty());
    CHECK(views.size() == 2);
    for (const ViewTemplate &view : views)
    {
        bool listsScene = false;
        for (const std::string &file : view.files)
            listsScene = listsScene || file == view.scene;
        CHECK(listsScene);
    }
}

TEST(view_templates_copy_keeps_the_games_files)
{
    const fs::path templ = freshFolder("dl_view_template");
    const fs::path game = freshFolder("dl_view_template_game");
    write(templ / "template.json", R"({ // a comment
        "views": [ { "name": "Box", "scene": "scenes/box.scene.json",
                     "files": ["scenes/box.scene.json", "art/dialogue/box.png"] } ] })");
    write(templ / "scenes/box.scene.json", "template scene");
    write(templ / "art/dialogue/box.png", "template art");
    write(game / "art/dialogue/box.png", "the game's own art");

    std::string error;
    const std::vector<ViewTemplate> views = readViewTemplates(templ.string(), error);
    CHECK(error.empty() && views.size() == 1 && views[0].name == "Box");
    const ViewTemplateCopy copy = copyViewTemplate(views[0], templ.string(), game.string());
    CHECK(copy.errors.empty());
    CHECK(copy.copied == std::vector<std::string>{"scenes/box.scene.json"});
    CHECK(copy.kept == std::vector<std::string>{"art/dialogue/box.png"});
    CHECK(read(game / "scenes/box.scene.json") == "template scene");
    CHECK(read(game / "art/dialogue/box.png") == "the game's own art");
}

TEST(view_templates_refuse_missing_files_and_paths_outside)
{
    const fs::path templ = freshFolder("dl_view_template_bad");
    std::string error;
    write(templ / "template.json", R"({ "views": [ { "name": "Box", "scene": "a", "files": ["a"] } ] })");
    CHECK(readViewTemplates(templ.string(), error).empty() && error.find("missing file: a") != std::string::npos);
    write(templ / "template.json", R"({ "views": [ { "name": "Box", "scene": "a", "files": ["../a"] } ] })");
    CHECK(readViewTemplates(templ.string(), error).empty() && error.find("outside its folder") != std::string::npos);
    CHECK(readViewTemplates((templ / "nowhere").string(), error).empty() && !error.empty());
}
