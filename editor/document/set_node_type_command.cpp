#include "editor/document/set_node_type_command.h"

void SetNodeTypeCommand::apply(SceneFile &file)
{
    OrderedJson &node = file.nodes[size_t(node_)].value;
    before_ = node.value("type", std::string());
    node["type"] = type_; // an existing key keeps its place in the object
}

void SetNodeTypeCommand::revert(SceneFile &file) { file.nodes[size_t(node_)].value["type"] = before_; }
