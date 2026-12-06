#include "editor/document/value_edits/set_canvas_flag_command.h"

void SetCanvasFlagCommand::apply(SceneFile &file)
{
    before_.clear();
    for (int n : nodes_)
    {
        OrderedJson &node = file.nodes[size_t(n)].value;
        before_.push_back(node);
        if (on_)
            node[canvas_flags::key(flag_)] = true;
        else
            node.erase(canvas_flags::key(flag_)); // the default: no key
    }
}

void SetCanvasFlagCommand::revert(SceneFile &file)
{
    for (size_t i = 0; i < nodes_.size(); i++)
        file.nodes[size_t(nodes_[i])].value = before_[i];
}

std::string SetCanvasFlagCommand::label() const
{
    if (flag_ == CanvasFlag::Locked)
        return on_ ? "Lock" : "Unlock";
    return on_ ? "Group" : "Ungroup";
}
