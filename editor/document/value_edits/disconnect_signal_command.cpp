#include "editor/document/value_edits/disconnect_signal_command.h"

void DisconnectSignalCommand::apply(SceneFile &file)
{
    removed_ = file.connections[size_t(index_)];
    const OrderedJson &v = removed_.value;
    signal_ = v.is_object() && v.contains("signal") && v["signal"].is_string() ? v["signal"].get<std::string>() : "";
    file.connections.erase(file.connections.begin() + index_);
}

void DisconnectSignalCommand::revert(SceneFile &file)
{
    file.connections.insert(file.connections.begin() + index_, removed_);
}
