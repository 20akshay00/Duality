// DataTableFile: one of a game's data tables (data/NAME.json) as data, read and written. PC only:
// the build's tables run (tables_converter.h) reads it, the editor's Project Settings > Data edits it.
//
//     // Comments before the opening brace are kept when the editor writes the file.
//     {
//       "columns": {"name": "text", "hp": "int", "speed": "fx", "boss": "bool", "tags": "tags",
//                   "drop": "ref items", "loot": "weighted items"},
//       "rows": {
//         "slime": {"name": "Slime", "hp": 12, "speed": 0.5, "drop": "potion", "loot": [["potion", 1], ["", 3]]},
//         "bat": {"name": "Bat", "hp": 6, "tags": ["flying"]}
//       }
//     }
//
// A row's id and a column's name become C++ names in the generated tables.h
// (`tables::monsters::slime.hp`), so both are identifiers. A cell a row leaves out is 0, "", false,
// no tags, no row or no choices. A weighted cell is [row, weight] pairs, "" for a choice of nothing. Rows keep the file's order, which is the order `at(i)` lists them in.

#pragma once

#include <cstdint>
#include <string>
#include <vector>

enum class ColumnType
{
    Int,  // int32_t
    Fx,   // fx12: written as a decimal number, kept as raw 1/4096ths
    Bool,
    Text, // const char *
    Tags, // a list of names
    Ref,  // a row of another table (refTable), written as its id
    Weighted, // rows of another table (refTable) with whole-number weights, drawn by pick()
};

struct DataColumn
{
    std::string name;
    ColumnType type = ColumnType::Int;
    std::string refTable; // Ref and Weighted: the table its cells name rows of
};

struct WeightedChoice
{
    std::string row;    // a row id of the column's refTable, "" for nothing
    int32_t weight = 1; // 1 or more

    bool operator==(const WeightedChoice &) const = default;
};

struct DataCell
{
    int32_t number = 0;            // Int; Fx (raw); Bool (0 or 1)
    std::string text;              // Text; Ref (a row id, "" for none)
    std::vector<std::string> tags; // Tags
    std::vector<WeightedChoice> choices; // Weighted
};

struct DataRow
{
    std::string id;
    std::vector<DataCell> cells; // one per column, in the columns' order
};

struct DataTableFile
{
    std::string leadingComment; // the text before '{', kept as written ("" for none)
    std::vector<DataColumn> columns;
    std::vector<DataRow> rows;
};

// Reads a table's text. False, with every problem in `errors` ("slime: hp must be a whole number"),
// if it isn't valid; `out` then holds what could be read. References to other tables are checked by
// the folder (data_folder.h), which knows them.
bool readDataTableFile(const std::string &text, DataTableFile &out, std::vector<std::string> &errors);

// The file's text: the leading comment, the columns on one line, then one row per line, cells at their
// defaults left out.
std::string writeDataTableFile(const DataTableFile &table);

// A column's type as the file writes it ("int", "ref items").
std::string columnTypeText(const DataColumn &column);
// Parses a type ("fx", "ref monsters") into `column`; false if it names none.
bool parseColumnType(const std::string &text, DataColumn &column);

// A problem with a name that becomes a C++ name (a table, column or row; "" if fine): empty, not
// starting with a letter, a character other than letters, digits and '_', or a C++ keyword.
std::string identifierProblem(const std::string &name);
// A problem with a weighted cell's choices ("" if fine): a weight below 1, weights summing past
// 2^31 - 1, or a row (or nothing) named twice. Whether the rows exist is the folder's check.
std::string weightedChoicesProblem(const std::vector<WeightedChoice> &choices);
// A problem with a tag ("" if fine): empty, or a character other than letters, digits and '_'.
std::string tagProblem(const std::string &tag);
// A problem with a row id in `table` ("" if fine): identifierProblem, a name the table's namespace
// already uses (Row, rows, find, count, at), the id of another row (`except`: its own index), or a
// hash equal to another's (saves store the hash) or to 0.
std::string rowIdProblem(const DataTableFile &table, const std::string &id, int except = -1);
// A problem with a column name in `table` ("" if fine): identifierProblem, `id` or `hash` (every row
// has them), or another column's name (`except`: its own index).
std::string columnNameProblem(const DataTableFile &table, const std::string &name, int except = -1);

// fx12 conversions as the file writes them: the shortest decimal that reads back to the same raw value.
std::string fxText(int32_t raw);
// Parses a decimal into raw 1/4096ths (rounded to nearest); false if it isn't a number or is out of fx12's range.
bool parseFx(const std::string &text, int32_t &raw);

// The index of the column named `name`, or -1.
int columnIndex(const DataTableFile &table, const std::string &name);
// The index of the row with id `id`, or -1.
int rowIndex(const DataTableFile &table, const std::string &id);
