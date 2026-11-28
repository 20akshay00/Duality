// SetNodeTypeCommand: give a node of the file another type (its "type"): what
// "Attach script" does once it has written the class (docs/editor-plan.md, section 5.4),
// "Change type" and "Detach script".
// The node's properties stay as they are; one the new type doesn't have is the game's
// to report, and the inspector lists it under "Not in the type".
// An instance's "type" is a script on it (a type derived from its scene root's); ""
// removes it, so the instance is its scene root's type again.

#pragma once

#include "editor/document/scene_command.h"

class SetNodeTypeCommand : public SceneCommand
{
public:
    SetNodeTypeCommand(int node, std::string type) : node_(node), type_(std::move(type)) {}

    void apply(SceneFile &file) override;
    void revert(SceneFile &file) override;
    std::string label() const override { return type_.empty() ? "Detach script" : "Set type to " + type_; }

private:
    int node_;
    std::string type_, before_;
};
