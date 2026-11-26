// AddNodeCommand: a new node as the last child of `parent`: a type ({ "type": "Sprite2D" })
// or an instance ({ "instance": "coin" }), with any props. Its name is made unique among
// its siblings (coin, coin2, ...). The new node is selected.

#pragma once

#include "editor/document/tree_edit_command.h"

class AddNodeCommand : public TreeEditCommand
{
public:
    // `node`: the entry without "parent" (set here); "name" is the wished-for name.
    AddNodeCommand(int parent, OrderedJson node) : parent_(parent), node_(std::move(node)) {}
    std::string label() const override { return "Add " + node_.value("name", std::string("node")); }

protected:
    void change(SceneFile &file) override;

private:
    int parent_;
    OrderedJson node_;
};
