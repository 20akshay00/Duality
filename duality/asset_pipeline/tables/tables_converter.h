// The tables run: a game's data/ folder (data_folder.h) -> build/tables/tables.h, a typed Row struct
// and a named constant per row for each table, and tables.cpp, the rows themselves. The items table
// also registers the engine's item kinds (duality/items/item_table.h). PC only, run by dltables: dlscene
// linked without the game's sources, since those include tables.h and dlscene would need it to build.

#pragma once

#include "duality/asset_pipeline/project/generated_cpp.h"
#include "duality/asset_pipeline/tables/data_folder.h"

#include <string>

struct GeneratedTables
{
    std::string header; // tables.h
    GeneratedCpp source; // tables.cpp, or the problems
};

// The code for tables already read and checked (no tables: an empty namespace, no items).
GeneratedTables tablesCode(const DataFolder &folder);

// The run: reads `dataDir` (no folder: no tables) and gives its code or its problems.
GeneratedTables makeTablesCode(const std::string &dataDir);
