#include "editor/document/scene_queries/kept_scene_files.h"

#include <map>

namespace {

struct KeptScene
{
    std::string text;
    std::shared_ptr<const SceneFile> file; // nullptr: the text isn't a scene file
    bool read = false;
};

std::map<std::string, KeptScene> &keptScenes()
{
    static std::map<std::string, KeptScene> scenes;
    return scenes;
}

} // namespace

std::shared_ptr<const SceneFile> keptSceneFile(const std::string &name, const std::string &text)
{
    KeptScene &kept = keptScenes()[name];
    if (kept.read && kept.text == text)
        return kept.file;
    auto file = std::make_shared<SceneFile>();
    std::string error;
    kept.text = text;
    kept.file = readSceneFile(text, *file, error) ? std::move(file) : nullptr;
    kept.read = true;
    return kept.file;
}
