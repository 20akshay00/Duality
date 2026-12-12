// AddRootNodeCommand: an empty scene's root, a node named after its type ({ "type": "Node2D" }
// is called Node2D, as Godot names a new scene's root). Does nothing in a scene that has a root.
// The root is selected; undo leaves the scene empty again.

#pragma once

#include "editor/document/undo/tree_edit_command.h"

#include <string>

class AddRootNodeCommand : public TreeEditCommand
{
public:
    explicit AddRootNodeCommand(std::string type) : type_(std::move(type)) {}
    std::string label() const override { return "Add root " + type_; }

protected:
    void change(SceneFile &file) override;

private:
    std::string type_;
};
