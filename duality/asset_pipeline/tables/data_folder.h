// A game's data/ folder: every table in it (data_table_file.h), read and checked against each other.
// PC only: the tables run (tables_converter.h), ink's item names (stories/) and the editor read it.
//
// A table's name is its file's stem (data/monsters.json -> monsters), so it is an identifier too. The
// folder checks what one file can't: that a `ref TABLE` column names a table here and each of its cells
// a row of it, that the items table (data/items.json, the engine's item kinds) gives its item
// columns (name, description, icon, max, tags) the types and ranges ItemDef holds, and that the
// flags table (data/flags.json) gives its `start` column a type FlagDef holds.

#pragma once

#include "duality/asset_pipeline/tables/data_table_file.h"

#include <string>
#include <vector>

struct DataTable
{
    std::string name; // the file's stem
    DataTableFile file;
};

struct DataFolder
{
    std::vector<DataTable> tables; // by name
};

// The table the engine's items come from (data/items.json).
inline constexpr const char *ITEMS_TABLE = "items";

// Where the items table keeps ItemDef's fields: each its column's index, or -1 if the table has no such
// column (then the item has the default: its id as the name, no description, icon 0, no limit, no tags).
struct ItemColumns
{
    int name = -1, description = -1, icon = -1, max = -1, tags = -1;
};
ItemColumns itemColumns(const DataTableFile &items);

// The table the engine's flags come from (data/flags.json, docs/game-features-plan.md F15). Its rows are
// the flags; its `start` column (int or bool, optional) the value each has before the game sets it.
inline constexpr const char *FLAGS_TABLE = "flags";
// The `start` column's index, or -1 if the table has none (every flag starts at 0).
int flagStartColumn(const DataTableFile &flags);

// Reads every data/*.json in `dir` (no folder: no tables) and checks them together. Every problem goes to
// `errors` as a whole line ("data/monsters.json: error: slime: drop: items has no row 'potoin'"); false if
// there was any. `out` holds what could be read.
bool readDataFolder(const std::string &dir, DataFolder &out, std::vector<std::string> &errors);

// The problems between tables, and the items table's, each as (table, message).
// readDataFolder runs it; the editor runs it after each edit.
std::vector<std::pair<std::string, std::string>> dataFolderProblems(const DataFolder &folder);

// The table named `name`, or nullptr.
const DataTable *findTable(const DataFolder &folder, const std::string &name);
