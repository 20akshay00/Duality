#include "editor/document/set_node_type_command.h"

namespace {

void setType(OrderedJson &node, const std::string &type)
{
    if (type.empty())
        node.erase("type");
    else
        node["type"] = type; // an existing key keeps its place in the object
}

} // namespace

void SetNodeTypeCommand::apply(SceneFile &file)
{
    OrderedJson &node = file.nodes[size_t(node_)].value;
    before_ = node.contains("type") && node["type"].is_string() ? node["type"].get<std::string>() : "";
    setType(node, type_);
}

void SetNodeTypeCommand::revert(SceneFile &file) { setType(file.nodes[size_t(node_)].value, before_); }
