#include "editor/document/value_edits/set_editable_children_command.h"

void SetEditableChildrenCommand::apply(SceneFile &file)
{
    OrderedJson &node = file.nodes[size_t(node_)].value;
    before_ = node;
    if (editable_)
        node["editable"] = true;
    else
        node.erase("editable"); // the default: no key
}

void SetEditableChildrenCommand::revert(SceneFile &file) { file.nodes[size_t(node_)].value = before_; }
