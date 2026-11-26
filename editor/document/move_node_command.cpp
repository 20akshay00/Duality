#include "editor/document/move_node_command.h"

#include "editor/document/scene_paths.h"

void MoveNodeCommand::change(SceneFile &file)
{
    const int count = int(file.nodes.size());
    if (node_ <= 0 || node_ >= count || newParent_ < 0 || newParent_ >= count)
        return;
    const std::string from = scene_paths::pathOf(file, node_);
    const std::string parentPath = newParent_ == 0 ? "" : scene_paths::pathOf(file, newParent_);
    if (newParent_ != 0 && scene_paths::isInside(parentPath, from))
        return; // into itself
    name_ = scene_paths::nameOf(file, node_);

    // Take the branch out, in its order.
    const std::vector<int> branch = scene_paths::subtree(file, node_);
    std::vector<SceneFileEntry> taken;
    for (int i : branch)
        taken.push_back(file.nodes[size_t(i)]);
    for (auto it = branch.rbegin(); it != branch.rend(); ++it)
        file.nodes.erase(file.nodes.begin() + *it);

    // Its name and path under the new parent; what named the old ones follows.
    const int parent = newParent_ == 0 ? 0 : scene_paths::find(file, parentPath);
    const std::string name = scene_paths::uniqueChildName(file, parent, name_);
    const std::string to = parentPath.empty() ? name : parentPath + "/" + name;
    taken[0].value["name"] = name;
    taken[0].value["parent"] = parentPath.empty() ? "." : parentPath;
    for (size_t k = 1; k < taken.size(); k++)
        taken[k].value["parent"] = scene_paths::moved(taken[k].value.value("parent", std::string(".")), from, to);
    scene_paths::movePaths(file, from, to);

    const int at = scene_paths::insertionIndex(file, parent, position_);
    file.nodes.insert(file.nodes.begin() + at, taken.begin(), taken.end());
    selectAfter_ = at;
}
