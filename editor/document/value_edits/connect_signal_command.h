// ConnectSignalCommand: a new entry in the scene file's "connections" (the Signals panel's
// Connect), at the end of the list:
//
//     { "from": "Button", "signal": "pressed", "to": ".", "method": "onStart" }
//
// Paths as signal_connections.h writes them ("." for the root).

#pragma once

#include "editor/document/undo/scene_command.h"

class ConnectSignalCommand : public SceneCommand
{
public:
    ConnectSignalCommand(std::string from, std::string signal, std::string to, std::string method);

    void apply(SceneFile &file) override;
    void revert(SceneFile &file) override;
    std::string label() const override { return "Connect " + signal_; }

private:
    std::string from_, signal_, to_, method_;
};
