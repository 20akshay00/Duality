// AddNodeCommand: a new node as the last child of `parent`: a type ({ "type": "Sprite2D" })
// or an instance ({ "instance": "coin" }), with any props. Its name is made unique among
// its siblings (coin, coin2, ...). The new node is selected.
//
// `inner` places it inside the instance `parent` is, under the node at that path there
// ("Skeleton3D": Godot's editable children); `innerNames` are the names that node's own
// children (from the instanced scene) already have.

#pragma once

#include "editor/document/undo/tree_edit_command.h"

#include <string>
#include <vector>

class AddNodeCommand : public TreeEditCommand
{
public:
    // `node`: the entry without "parent" (set here); "name" is the wished-for name.
    AddNodeCommand(int parent, OrderedJson node, std::string inner = "", std::vector<std::string> innerNames = {})
        : parent_(parent), node_(std::move(node)), inner_(std::move(inner)), innerNames_(std::move(innerNames)) {}
    std::string label() const override { return "Add " + node_.value("name", std::string("node")); }

protected:
    void change(SceneFile &file) override;

private:
    int parent_;
    OrderedJson node_;
    std::string inner_;
    std::vector<std::string> innerNames_;
};
