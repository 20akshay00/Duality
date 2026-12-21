// RegisteredFlagTable: the open game's flags table (data/flags.json) as the engine's flag table
// (flags::setTable) in the editor's process, for the Story panel's scratch flags: the story's flag
// functions look flags up as they do in the game. Plain C++, tested in tests/editor/project/.

#pragma once

#include "duality/asset_pipeline/tables/data_table_file.h"
#include "duality/flags/flag_table.h"

#include <string>
#include <vector>

class RegisteredFlagTable
{
public:
    RegisteredFlagTable() = default;
    RegisteredFlagTable(const RegisteredFlagTable &) = delete;
    RegisteredFlagTable &operator=(const RegisteredFlagTable &) = delete;
    ~RegisteredFlagTable(); // unregisters the table if it is the engine's

    // Reads `flagsPath` (UTF-8) and makes it the engine's table. No file: no flags. A file with
    // problems registers what could be read. Returns the problems.
    std::vector<std::string> load(const std::string &flagsPath);

private:
    DataTableFile file_;
    std::vector<FlagDef> defs_;
};
