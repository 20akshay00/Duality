#include "editor/document/tree_edits/add_node_command.h"

#include "editor/document/scene_queries/scene_paths.h"

void AddNodeCommand::change(SceneFile &file)
{
    const std::string parentPath = scene_paths::placePath(file, parent_, inner_);
    // The canonical writer puts the keys in its own order.
    OrderedJson entry = node_;
    entry["name"] = scene_paths::uniqueChildNameAt(file, parentPath, node_.value("name", std::string("Node")), -1,
                                                   innerNames_);
    entry["parent"] = parentPath.empty() ? "." : parentPath;
    const int at = scene_paths::insertionIndexAt(file, parentPath);
    SceneFileEntry e;
    e.value = entry;
    file.nodes.insert(file.nodes.begin() + at, e);
    selectAfter_ = at;
}
