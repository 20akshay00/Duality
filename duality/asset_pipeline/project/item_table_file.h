// ItemTableFile: a game's items.json as data, read and written. PC only: the build's converter
// (item_table_converter.h) reads it, the editor's Project Settings > Items edit it.
//
//     // Comments before the opening brace are kept when the editor writes the file.
//     {
//       "potion":  { "name": "Potion", "description": "Heals 20 HP.", "icon": 3, "max": 99,
//                    "tags": ["consumable"], "data": { "heal": 20, "price": 30 } },
//       "old_key": { "name": "Old key", "max": 1, "tags": ["key"] }
//     }
//
// Each key is an item's id (letters, digits, '_'); every field is optional ("name" defaults to
// the id). Items keep the file's order, which is the order items::kindAt() lists them in.

#pragma once

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

struct ItemEntry
{
    std::string id;
    std::string name; // "" in the file: the id is shown
    std::string description;
    int icon = 0;     // 0 to 65535
    int max = 0;      // 0: no limit
    std::vector<std::string> tags;
    std::vector<std::pair<std::string, int32_t>> data; // in the file's order
};

struct ItemTableFile
{
    std::string leadingComment; // the text before '{', kept as written ("" for none)
    std::vector<ItemEntry> items;
};

// Reads items.json's text. False, with every problem in `errors` ("potion: max must be 0 or more"),
// if it isn't valid; `out` then holds what could be read. Refuses two ids with the same hash
// (saves store the hash).
bool readItemTableFile(const std::string &text, ItemTableFile &out, std::vector<std::string> &errors);

// The file's text: the leading comment, then one item per line, fields at their defaults left out.
std::string writeItemTableFile(const ItemTableFile &table);

// A problem with an id, a tag or a data key ("" if fine): empty, or a character other than
// letters, digits and '_'.
std::string itemNameProblem(const std::string &name);
// A problem with an item id in `table` ("" if fine): itemNameProblem, the id of another item
// (`except`: its own index), or a hash equal to another's.
std::string itemIdProblem(const ItemTableFile &table, const std::string &id, int except = -1);
