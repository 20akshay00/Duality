#include "editor/document/delete_node_command.h"

#include "editor/document/scene_paths.h"

#include <algorithm>

void DeleteNodeCommand::change(SceneFile &file)
{
    if (node_ <= 0 || node_ >= int(file.nodes.size()))
        return;
    name_ = scene_paths::nameOf(file, node_);
    const std::string path = scene_paths::pathOf(file, node_);
    const std::string parentPath = file.nodes[size_t(node_)].value.value("parent", std::string("."));
    std::vector<int> doomed = scene_paths::subtree(file, node_);
    std::sort(doomed.rbegin(), doomed.rend()); // from the back: the others' indices stay valid
    for (int i : doomed)
        file.nodes.erase(file.nodes.begin() + i);
    auto touches = [&](const SceneFileEntry &c) {
        auto inside = [&](const char *key) {
            return c.value.contains(key) && c.value[key].is_string() &&
                   scene_paths::isInside(c.value[key].get<std::string>(), path);
        };
        return inside("from") || inside("to");
    };
    file.connections.erase(std::remove_if(file.connections.begin(), file.connections.end(), touches),
                           file.connections.end());
    selectAfter_ = parentPath == "." ? 0 : scene_paths::find(file, parentPath);
}
