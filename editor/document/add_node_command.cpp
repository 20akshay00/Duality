#include "editor/document/add_node_command.h"

#include "editor/document/scene_paths.h"

void AddNodeCommand::change(SceneFile &file)
{
    // The canonical writer puts the keys in its own order.
    OrderedJson entry = node_;
    entry["name"] = scene_paths::uniqueChildName(file, parent_, node_.value("name", std::string("Node")));
    entry["parent"] = parent_ == 0 ? "." : scene_paths::pathOf(file, parent_);
    const int at = scene_paths::insertionIndex(file, parent_);
    SceneFileEntry e;
    e.value = entry;
    file.nodes.insert(file.nodes.begin() + at, e);
    selectAfter_ = at;
}
