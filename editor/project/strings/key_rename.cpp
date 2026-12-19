#include "editor/project/strings/key_rename.h"

#include "duality/asset_pipeline/project/utf8_path.h"
#include "editor/document/value_edits/set_properties_command.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace {

bool isText(const OrderedJson &props, const std::string &key)
{
    if (!props.is_object())
        return false;
    const auto it = props.find("text");
    return it != props.end() && it->is_string() && it->get<std::string>() == key;
}

bool readFile(const fs::path &path, std::string &out)
{
    std::ifstream file(path, std::ios::binary);
    if (!file)
        return false;
    std::stringstream text;
    text << file.rdbuf();
    out = text.str();
    return true;
}

} // namespace

std::unique_ptr<CommandGroup> keyRenameCommand(const SceneFile &file, const std::string &oldKey,
                                               const std::string &newKey,
                                               const std::function<bool(const std::string &type)> &isLabelType)
{
    auto group = std::make_unique<CommandGroup>("Rename key " + oldKey);
    const OrderedJson values = {{"text", newKey}};
    for (size_t i = 0; i < file.nodes.size(); i++)
    {
        const OrderedJson &node = file.nodes[i].value;
        // An instance's root has no type here (it is the other scene's): its text is taken as a Label's.
        const bool label = node.contains("instance") || (node.contains("type") && node["type"].is_string() &&
                                                         isLabelType(node["type"].get<std::string>()));
        if (label && node.contains("props") && isText(node["props"], oldKey))
            group->add(std::make_unique<SetPropertiesCommand>(int(i), "", values, "Rename key"));
        if (node.contains("overrides") && node["overrides"].is_object())
            for (const auto &[inner, props] : node["overrides"].items())
                if (isText(props, oldKey))
                    group->add(std::make_unique<SetPropertiesCommand>(int(i), inner, values, "Rename key"));
    }
    if (group->size() == 0)
        return nullptr;
    return group;
}

std::vector<std::string> renameKeyInSceneFiles(const std::string &folder, const std::string &oldKey,
                                               const std::string &newKey,
                                               const std::function<bool(const std::string &type)> &isLabelType,
                                               const std::vector<std::string> &skip,
                                               std::vector<std::string> &errors)
{
    std::vector<std::string> changed;
    const fs::path scenes = utf8Path(folder + "/scenes");
    std::error_code ec;
    if (!fs::is_directory(scenes, ec))
        return changed;
    const std::string suffix = ".scene.json";
    std::vector<fs::path> files;
    for (const auto &entry : fs::recursive_directory_iterator(scenes, ec))
    {
        const std::u8string fileName = entry.path().filename().u8string();
        const std::string name(fileName.begin(), fileName.end());
        if (entry.is_regular_file() && name.size() > suffix.size() &&
            name.compare(name.size() - suffix.size(), suffix.size(), suffix) == 0)
            files.push_back(entry.path());
    }
    std::sort(files.begin(), files.end());
    for (const fs::path &path : files)
    {
        const std::u8string relative = path.lexically_relative(scenes).generic_u8string();
        std::string sceneName(relative.begin(), relative.end());
        sceneName.resize(sceneName.size() - suffix.size());
        if (std::find(skip.begin(), skip.end(), sceneName) != skip.end())
            continue;
        std::string text, error;
        SceneFile file;
        if (!readFile(path, text) || !readSceneFile(text, file, error))
        {
            errors.push_back("scenes/" + sceneName + suffix + ": can't read it" + (error.empty() ? "" : ": " + error));
            continue;
        }
        std::unique_ptr<CommandGroup> command = keyRenameCommand(file, oldKey, newKey, isLabelType);
        if (!command)
            continue;
        command->apply(file);
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        if (!(out << writeSceneFile(file)) || !out.flush())
        {
            errors.push_back("scenes/" + sceneName + suffix + ": can't write it");
            continue;
        }
        changed.push_back(sceneName);
    }
    return changed;
}

std::vector<std::string> keyLiterals(const std::string &folder, const std::string &key)
{
    std::vector<std::string> places;
    const fs::path source = utf8Path(folder + "/source");
    std::error_code ec;
    if (!fs::is_directory(source, ec))
        return places;
    std::vector<fs::path> files;
    for (const auto &entry : fs::recursive_directory_iterator(source, ec))
        if (entry.is_regular_file())
        {
            const std::string ext = entry.path().extension().string();
            if (ext == ".h" || ext == ".hpp" || ext == ".cpp")
                files.push_back(entry.path());
        }
    std::sort(files.begin(), files.end());
    const std::string literal = "\"" + key + "\"";
    for (const fs::path &path : files)
    {
        std::ifstream file(path, std::ios::binary);
        std::string line;
        for (int number = 1; std::getline(file, line); number++)
            if (line.find(literal) != std::string::npos)
            {
                const std::u8string relative = path.lexically_relative(utf8Path(folder)).generic_u8string();
                places.push_back(std::string(relative.begin(), relative.end()) + ":" + std::to_string(number));
            }
    }
    return places;
}
