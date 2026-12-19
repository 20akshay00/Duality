// The item converter: a game's items.json (item_table_file.h) -> a generated .cpp that registers the
// item table at start-up (duality/items/item_table.h). PC only, run by dlscene.

#pragma once

#include "duality/asset_pipeline/project/generated_cpp.h"
#include "duality/asset_pipeline/project/item_table_file.h"

#include <string>

// The .cpp for a table read from items.json (an empty table registers nothing).
std::string itemTableCpp(const ItemTableFile &table);

// The items run: the game's items.json into the generated items.cpp; no file (an empty `path`, or one
// that doesn't exist) gives a game with no items.
GeneratedCpp makeItemsCpp(const std::string &path);
