// The editor's own executable: when it was built, and the engine it belongs to. The editor is rebuilt with every engine
// change, so a game's build/registry.json older than it may lack the engine's newest types
// (RegistryRefresh::watch).

#pragma once

#include <filesystem>
#include <string>

// Its file's time; file_time_type::min() if it can't be found.
std::filesystem::file_time_type editorBuiltAt();

// The duality folder this editor lives in (its build/editor/), UTF-8 with '/' separators, no '/' at the end.
std::string editorEngineFolder();
