#include "editor/document/value_edits/set_property_command.h"

void SetPropertyCommand::apply(SceneFile &file)
{
    OrderedJson &node = file.nodes[size_t(node_)].value;
    propsBefore_ = node.contains("props") ? std::optional<OrderedJson>(node["props"]) : std::nullopt;
    if (value_)
        node["props"][property_] = *value_; // a new property goes after the others
    else if (node.contains("props"))
    {
        node["props"].erase(property_);
        if (node["props"].empty())
            node.erase("props");
    }
}

void SetPropertyCommand::revert(SceneFile &file)
{
    // The whole object as it was, so the properties keep their order. (Where "props"
    // sits among the node's keys doesn't matter: the writer has a fixed order.)
    OrderedJson &node = file.nodes[size_t(node_)].value;
    if (propsBefore_)
        node["props"] = *propsBefore_;
    else
        node.erase("props");
}
