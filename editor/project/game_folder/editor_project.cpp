#include "editor/project/game_folder/editor_project.h"

#include "duality/asset_pipeline/art/art_converter.h" // setMarkupColors
#include "duality/asset_pipeline/project/utf8_path.h"
#include "duality/asset_pipeline/scenes/scene_converter.h" // setProjectScreenPlan

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>

bool EditorProject::open(const std::string &folder, std::string &error)
{
    const std::filesystem::path root = utf8Path(folder);
    std::ifstream in(root / "project.json", std::ios::binary);
    std::stringstream text;
    text << in.rdbuf();
    if (!in)
    {
        error = folder + ": no project.json (a game folder has one: docs/architecture.md, \"Using duality from a game\")";
        return false;
    }
    ProjectFile settings;
    std::vector<std::string> errors;
    if (!readProjectFile(text.str(), settings, errors))
    {
        error = folder + "/project.json: " + errors.front();
        return false;
    }
    folder_ = utf8Text(root.lexically_normal());
    std::replace(folder_.begin(), folder_.end(), '\\', '/');
    while (folder_.size() > 1 && folder_.back() == '/')
        folder_.pop_back();
    settings_ = settings;
    setProjectScreenPlan(settings.hasScreenPlan ? toScreenPlan(settings.screenPlan) : ScreenPlan::standard());
    setMarkupColors(projectLimit(settings, "markupColors")); // the art's bitmap colour check
    setProjectVramRecipe(settings.vramRecipe);
    rescan();
    return true;
}

std::string EditorProject::scenePath(const std::string &sceneName) const
{
    return folder_ + "/scenes/" + sceneName + ".scene.json";
}

void EditorProject::rescan()
{
    scenes_.clear();
    std::error_code ec;
    const std::string suffix = ".scene.json";
    for (const auto &entry : std::filesystem::directory_iterator(utf8Path(folder_ + "/scenes"), ec))
    {
        const std::string name = utf8Text(entry.path().filename());
        if (entry.is_regular_file() && name.size() > suffix.size() &&
            name.compare(name.size() - suffix.size(), suffix.size(), suffix) == 0)
            scenes_.push_back(name.substr(0, name.size() - suffix.size()));
    }
    std::sort(scenes_.begin(), scenes_.end());
}

bool EditorProject::setStartScene(const std::string &scene, std::string &error)
{
    if (!reloadSettings(error))
        return false;
    ProjectFile settings = settings_;
    settings.startScene = scene;
    std::ofstream out(utf8Path(folder_ + "/project.json"), std::ios::binary);
    out << writeProjectFile(settings);
    if (!out)
    {
        error = folder_ + "/project.json: can't write it";
        return false;
    }
    settings_ = settings;
    return true;
}

bool EditorProject::reloadSettings(std::string &error)
{
    std::ifstream in(utf8Path(folder_ + "/project.json"), std::ios::binary);
    std::stringstream text;
    text << in.rdbuf();
    ProjectFile settings;
    std::vector<std::string> errors;
    if (!in || !readProjectFile(text.str(), settings, errors))
    {
        error = folder_ + "/project.json: " + (errors.empty() ? std::string("can't be read") : errors.front());
        return false;
    }
    settings_ = settings;
    setProjectScreenPlan(settings.hasScreenPlan ? toScreenPlan(settings.screenPlan) : ScreenPlan::standard());
    setMarkupColors(projectLimit(settings, "markupColors")); // the art's bitmap colour check
    setProjectVramRecipe(settings.vramRecipe);
    return true;
}
