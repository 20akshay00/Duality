// The editor's own executable: when it was built. The editor is rebuilt with every engine
// change, so a game's build/registry.json older than it may lack the engine's newest types
// (RegistryRefresh::watch).

#pragma once

#include <filesystem>

// Its file's time; file_time_type::min() if it can't be found.
std::filesystem::file_time_type editorBuiltAt();
