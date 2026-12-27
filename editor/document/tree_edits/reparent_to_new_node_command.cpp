#include "editor/document/tree_edits/reparent_to_new_node_command.h"

#include "editor/document/scene_queries/scene_paths.h"
#include "editor/document/tree_edits/move_node_command.h"

#include <algorithm>

std::string ReparentToNewNodeCommand::pathAfter(const std::string &path) const
{
    std::string at = path;
    for (const auto &[from, to] : moves_)
        at = scene_paths::moved(at, from, to);
    return at;
}

void ReparentToNewNodeCommand::change(SceneFile &file)
{
    moves_.clear();
    std::vector<int> nodes = scene_paths::outermost(file, nodes_);
    nodes.erase(std::remove(nodes.begin(), nodes.end(), 0), nodes.end()); // not the root
    if (nodes.empty())
        return;
    // Where the first one is: its parent, and its place among the parent's children.
    const std::string firstPath = scene_paths::pathOf(file, nodes[0]);
    const size_t slash = firstPath.rfind('/');
    const std::string parentPath = slash == std::string::npos ? "" : firstPath.substr(0, slash);
    // (By path: the parent may be a node inside an instance, where this file added the node.)
    const std::vector<int> siblings = scene_paths::childrenAt(file, parentPath);
    const int place = int(std::find(siblings.begin(), siblings.end(), nodes[0]) - siblings.begin());

    // The nodes by path: indices change as the tree does.
    std::vector<std::string> paths;
    for (int n : nodes)
        paths.push_back(scene_paths::pathOf(file, n));

    OrderedJson entry = node_;
    const std::string name = scene_paths::uniqueChildNameAt(file, parentPath, node_.value("name", std::string("Node")));
    entry["name"] = name;
    entry["parent"] = parentPath.empty() ? "." : parentPath;
    SceneFileEntry e;
    e.value = entry;
    file.nodes.insert(file.nodes.begin() + scene_paths::insertionIndexAt(file, parentPath, place), e);
    const std::string newPath = parentPath.empty() ? name : parentPath + "/" + name;

    for (const std::string &path : paths)
    {
        const int node = scene_paths::find(file, path), into = scene_paths::find(file, newPath);
        if (node > 0 && into >= 0)
        {
            MoveNodeCommand move(node, into);
            move.apply(file); // (its own snapshot is unused: this one reverts all)
            moves_.push_back({path, move.pathAfter(path)});
        }
    }
    selectAfter_ = scene_paths::find(file, newPath);
}
