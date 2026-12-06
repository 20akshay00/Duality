// DisconnectSignalCommand: removes one entry of the scene file's "connections" (the
// Signals panel's Disconnect); undo puts it back where it was, comments included.

#pragma once

#include "editor/document/undo/scene_command.h"

class DisconnectSignalCommand : public SceneCommand
{
public:
    explicit DisconnectSignalCommand(int connection) : index_(connection) {}

    void apply(SceneFile &file) override;
    void revert(SceneFile &file) override;
    std::string label() const override { return "Disconnect " + signal_; }

private:
    int index_;
    SceneFileEntry removed_;
    std::string signal_;
};
