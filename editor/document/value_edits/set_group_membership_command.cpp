#include "editor/document/value_edits/set_group_membership_command.h"

void SetGroupMembershipCommand::apply(SceneFile &file)
{
    before_.clear();
    for (int n : nodes_)
    {
        OrderedJson &node = file.nodes[size_t(n)].value;
        before_.push_back(node);
        OrderedJson groups = node.contains("groups") && node["groups"].is_array() ? node["groups"] : OrderedJson::array();
        OrderedJson kept = OrderedJson::array();
        bool had = false;
        for (const OrderedJson &g : groups)
        {
            had = had || g == group_;
            if (in_ || g != group_)
                kept.push_back(g); // adding keeps the order; removing drops it
        }
        if (in_ && !had)
            kept.push_back(group_);
        if (kept.empty())
            node.erase("groups"); // the default: no key
        else
            node["groups"] = std::move(kept);
    }
}

void SetGroupMembershipCommand::revert(SceneFile &file)
{
    for (size_t i = 0; i < nodes_.size(); i++)
        file.nodes[size_t(nodes_[i])].value = before_[i];
}

std::string SetGroupMembershipCommand::label() const
{
    return in_ ? "Add to group '" + group_ + "'" : "Remove from group '" + group_ + "'";
}
