#include "editor/document/value_edits/connect_signal_command.h"

#include <utility>

ConnectSignalCommand::ConnectSignalCommand(std::string from, std::string signal, std::string to, std::string method)
    : from_(std::move(from)), signal_(std::move(signal)), to_(std::move(to)), method_(std::move(method))
{
}

void ConnectSignalCommand::apply(SceneFile &file)
{
    SceneFileEntry entry;
    entry.value = OrderedJson::object();
    entry.value["from"] = from_;
    entry.value["signal"] = signal_;
    entry.value["to"] = to_;
    entry.value["method"] = method_;
    file.connections.push_back(std::move(entry));
}

// The history reverts in order, so the entry this added is still the last one.
void ConnectSignalCommand::revert(SceneFile &file) { file.connections.pop_back(); }
