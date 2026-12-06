// SetPropertyCommand: give a node's property a value, or remove it (back to the
// type's default). Undo restores the node's "props" exactly, in their order.

#pragma once

#include "editor/document/undo/scene_command.h"

#include <optional>

class SetPropertyCommand : public SceneCommand
{
public:
    // `value`: nullopt removes the property.
    SetPropertyCommand(int node, std::string property, std::optional<OrderedJson> value)
        : node_(node), property_(std::move(property)), value_(std::move(value)) {}

    void apply(SceneFile &file) override;
    void revert(SceneFile &file) override;
    std::string label() const override { return (value_ ? "Set " : "Reset ") + property_; }

private:
    int node_;
    std::string property_;
    std::optional<OrderedJson> value_;
    std::optional<OrderedJson> propsBefore_; // the whole "props" object before (nullopt: there was none)
};
