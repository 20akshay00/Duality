#include "editor/document/tree_edits/add_root_node_command.h"

void AddRootNodeCommand::change(SceneFile &file)
{
    if (!file.nodes.empty())
        return;
    SceneFileEntry root;
    root.value = OrderedJson{{"name", type_}, {"type", type_}};
    file.nodes.push_back(root);
    selectAfter_ = 0;
}
