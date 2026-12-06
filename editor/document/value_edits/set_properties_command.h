// SetPropertiesCommand: give one node several property values at once (a move, a
// rotation, a scale from the canvas), as one step of undo.
//
// The node is one of the file's (its "props"), or a node inside an instance (Godot's
// way of editing an instanced scene's insides): the values then go into the instance
// node's "overrides" under the inner path, and the instanced scene's own file is left
// alone (docs/learning/scenes.html, section 8):
//
//     { "name": "Level", "instance": "level1", "parent": ".",
//       "overrides": { "Objects/Coin3": { "position": [120, 64] } } }
//
// Undo restores the node's whole object as it was (its properties in their order).

#pragma once

#include "editor/document/undo/scene_command.h"

class SetPropertiesCommand : public SceneCommand
{
public:
    // `values`: an object, property name -> value (null: remove the property, or the
    // override). `inner`: "" for the node itself, else the path inside the instance `node` is.
    SetPropertiesCommand(int node, std::string inner, OrderedJson values, std::string label)
        : node_(node), inner_(std::move(inner)), values_(std::move(values)), label_(std::move(label)) {}

    void apply(SceneFile &file) override;
    void revert(SceneFile &file) override;
    std::string label() const override { return label_; }

private:
    int node_;
    std::string inner_;
    OrderedJson values_;
    std::string label_;
    OrderedJson before_; // the node's object before
};
