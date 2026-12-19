// RegisteredItemTable: the open game's items.json as the engine's item table (items::setTable) in
// the editor's process, for the Story panel's scratch bag: the story's item functions look items up
// as they do in the game. Plain C++, tested in tests/editor/project/.

#pragma once

#include "duality/asset_pipeline/project/item_table_file.h"
#include "duality/items/item_table.h"

#include <string>
#include <vector>

class RegisteredItemTable
{
public:
    RegisteredItemTable() = default;
    RegisteredItemTable(const RegisteredItemTable &) = delete;
    RegisteredItemTable &operator=(const RegisteredItemTable &) = delete;
    ~RegisteredItemTable(); // unregisters the table if it is the engine's

    // Reads `itemsPath` (UTF-8) and makes it the engine's table. No file: no items. A file with
    // problems registers what could be read. Returns the problems ("potion: max must be 0 or more").
    std::vector<std::string> load(const std::string &itemsPath);

private:
    ItemTableFile file_;
    std::vector<std::vector<const char *>> tags_;
    std::vector<std::vector<ItemValue>> values_;
    std::vector<ItemDef> defs_;
};
