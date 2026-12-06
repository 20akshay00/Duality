#include "editor/document/value_edits/set_properties_command.h"

void SetPropertiesCommand::apply(SceneFile &file)
{
    OrderedJson &node = file.nodes[size_t(node_)].value;
    before_ = node;
    const char *group = inner_.empty() ? "props" : "overrides";
    OrderedJson &target = inner_.empty() ? node["props"] : node["overrides"][inner_];
    if (!target.is_object())
        target = OrderedJson::object();
    for (auto it = values_.begin(); it != values_.end(); ++it)
        if (it.value().is_null())
            target.erase(it.key());
        else
            target[it.key()] = it.value(); // an existing property keeps its place; a new one goes last
    // Nothing left: no empty objects in the file.
    if (target.empty())
    {
        if (inner_.empty())
            node.erase("props");
        else
            node["overrides"].erase(inner_);
    }
    if (node.contains(group) && node[group].empty())
        node.erase(group);
}

void SetPropertiesCommand::revert(SceneFile &file) { file.nodes[size_t(node_)].value = before_; }
