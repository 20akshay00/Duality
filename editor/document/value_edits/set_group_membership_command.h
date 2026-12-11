// SetGroupMembershipCommand: puts nodes in a group or takes them out (scene_queries/node_groups.h).
// Saved as "groups": [...] on each node's entry, in the order added; no groups is no key.

#pragma once

#include "editor/document/undo/scene_command.h"

#include <string>
#include <vector>

class SetGroupMembershipCommand : public SceneCommand
{
public:
    SetGroupMembershipCommand(std::vector<int> nodes, std::string group, bool in)
        : nodes_(std::move(nodes)), group_(std::move(group)), in_(in)
    {
    }

    void apply(SceneFile &file) override;
    void revert(SceneFile &file) override;
    std::string label() const override;

private:
    std::vector<int> nodes_;
    std::string group_;
    bool in_;
    std::vector<OrderedJson> before_; // each node's object before
};
