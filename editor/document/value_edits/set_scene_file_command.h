// SetSceneFileCommand: replace a whole scene with another version of it, made outside the
// document's own commands: a rename of the assets it names (editor/project/game_folder/
// file_operations.h), applied to an open scene so it can be undone like any edit.

#pragma once

#include "editor/document/undo/scene_command.h"

#include <string>

class SetSceneFileCommand : public SceneCommand
{
public:
    SetSceneFileCommand(SceneFile after, std::string label) : after_(std::move(after)), label_(std::move(label)) {}

    void apply(SceneFile &file) override
    {
        before_ = file;
        file = after_;
    }
    void revert(SceneFile &file) override { file = before_; }
    std::string label() const override { return label_; }

private:
    SceneFile after_, before_;
    std::string label_;
};
