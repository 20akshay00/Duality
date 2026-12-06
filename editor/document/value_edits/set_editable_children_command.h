// SetEditableChildrenCommand: Godot's "Editable children" on an instance node: with it,
// the editor lists the instance's insides in the tree and a click on the canvas picks
// them (to edit as overrides); without it, the instance is one node, as in its scene.
// Saved as "editable": true on the instance's entry; the game ignores it.

#pragma once

#include "editor/document/undo/scene_command.h"

class SetEditableChildrenCommand : public SceneCommand
{
public:
    SetEditableChildrenCommand(int node, bool editable) : node_(node), editable_(editable) {}

    void apply(SceneFile &file) override;
    void revert(SceneFile &file) override;
    std::string label() const override { return editable_ ? "Editable children" : "Children not editable"; }

private:
    int node_;
    bool editable_;
    OrderedJson before_; // the node's object before
};
