// CommandGroup: several commands as one step of undo (an edit to every selected node:
// a move, a property set in the inspector). apply() runs them in order, revert() in
// reverse, so each finds the file as it left it.

#pragma once

#include "editor/document/undo/scene_command.h"

#include <memory>
#include <vector>

class CommandGroup : public SceneCommand
{
public:
    explicit CommandGroup(std::string label) : label_(std::move(label)) {}
    void add(std::unique_ptr<SceneCommand> command) { commands_.push_back(std::move(command)); }
    size_t size() const { return commands_.size(); }

    void apply(SceneFile &file) override
    {
        for (auto &c : commands_)
            c->apply(file);
    }
    void revert(SceneFile &file) override
    {
        for (auto it = commands_.rbegin(); it != commands_.rend(); ++it)
            (*it)->revert(file);
    }
    std::string label() const override { return label_; }
    bool movesNodes() const override
    {
        for (const auto &c : commands_)
            if (c->movesNodes())
                return true;
        return false;
    }
    std::string pathAfter(const std::string &path) const override
    {
        std::string at = path;
        for (const auto &c : commands_)
            at = c->pathAfter(at);
        return at;
    }

private:
    std::string label_;
    std::vector<std::unique_ptr<SceneCommand>> commands_;
};
