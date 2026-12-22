#include "duality/asset_pipeline/tables/tables_converter.h"

#include "duality/core/hash.h"

#include <cstdio>

namespace {

// A C++ string literal. Bytes past ASCII (UTF-8) go as they are; control characters as octal
// escapes, which never swallow the digits after them (they take at most three).
std::string literal(const std::string &text)
{
    std::string out = "\"";
    for (char c : text)
    {
        const unsigned char u = static_cast<unsigned char>(c);
        if (c == '"' || c == '\\')
            out += std::string("\\") + c;
        else if (u < 0x20 || u == 0x7f)
        {
            char esc[8];
            std::snprintf(esc, sizeof esc, "\\%03o", u);
            out += esc;
        }
        else
            out += c;
    }
    return out + "\"";
}

std::string hashLiteral(const std::string &id)
{
    char hash[16];
    std::snprintf(hash, sizeof hash, "0x%08xu", unsigned(core::hashName(id.c_str())));
    return hash;
}

std::string fieldType(const DataColumn &column)
{
    switch (column.type)
    {
    case ColumnType::Int: return "int32_t";
    case ColumnType::Fx: return "::fx12";
    case ColumnType::Bool: return "bool";
    case ColumnType::Text: return "const char *";
    case ColumnType::Tags: return "Tags";
    case ColumnType::Ref: return "const " + column.refTable + "::Row *";
    case ColumnType::Weighted: return "::WeightedRows<" + column.refTable + "::Row>";
    }
    return "";
}

// The name of a tags cell's array in tables.cpp (indexes: names joined with '_' could collide).
std::string tagsArray(size_t t, size_t r, size_t c)
{
    return "dlTags" + std::to_string(t) + "_" + std::to_string(r) + "_" + std::to_string(c);
}

// The name of a weighted cell's array of choices in tables.cpp.
std::string choicesArray(size_t t, size_t r, size_t c)
{
    return "dlChoices" + std::to_string(t) + "_" + std::to_string(r) + "_" + std::to_string(c);
}

// A row of `table` as tables.cpp points to it ("&monsters::rows[2]"), or nullptr for "".
std::string rowPointer(const DataFolder &folder, const std::string &table, const std::string &id)
{
    return id.empty() ? "nullptr" : "&" + table + "::rows[" + std::to_string(rowIndex(findTable(folder, table)->file, id)) + "]";
}

std::string cellCode(const DataFolder &folder, size_t t, size_t r, size_t c)
{
    const DataColumn &column = folder.tables[t].file.columns[c];
    const DataCell &cell = folder.tables[t].file.rows[r].cells[c];
    switch (column.type)
    {
    case ColumnType::Int: return std::to_string(cell.number);
    case ColumnType::Fx: return "::fx12::fromRaw(" + std::to_string(cell.number) + ")";
    case ColumnType::Bool: return cell.number ? "true" : "false";
    case ColumnType::Text: return literal(cell.text);
    case ColumnType::Tags:
        return cell.tags.empty() ? "{nullptr, 0}" : "{" + tagsArray(t, r, c) + ", " + std::to_string(cell.tags.size()) + "}";
    case ColumnType::Ref: return rowPointer(folder, column.refTable, cell.text);
    case ColumnType::Weighted:
    {
        int64_t total = 0;
        for (const WeightedChoice &choice : cell.choices)
            total += choice.weight;
        return cell.choices.empty() ? "{nullptr, 0, 0}"
                                    : "{" + choicesArray(t, r, c) + ", " + std::to_string(cell.choices.size()) + ", " +
                                          std::to_string(total) + "}";
    }
    }
    return "";
}

std::string tableHeader(const DataTable &table)
{
    const std::string n = std::to_string(table.file.rows.size());
    std::string out = "namespace " + table.name + " {\n\n/// A row of data/" + table.name + ".json.\nstruct Row\n{\n" +
                      "    const char *id; ///< the row's id (\"" + (table.file.rows.empty() ? "" : table.file.rows[0].id) +
                      "\")\n    uint32_t hash; ///< the hash of `id`: what a save stores\n";
    for (const DataColumn &column : table.file.columns)
        out += "    " + fieldType(column) + (column.type == ColumnType::Text || column.type == ColumnType::Ref ? "" : " ") +
               column.name + "; ///< " + columnTypeText(column) + "\n";
    out += "};\n\n";
    if (!table.file.rows.empty())
    {
        out += "extern const Row rows[" + n + "];\n";
        for (size_t r = 0; r < table.file.rows.size(); ++r)
            out += "inline const Row &" + table.file.rows[r].id + " = rows[" + std::to_string(r) + "];\n";
        out += "\n";
    }
    out += "/// The row with this id, or nullptr.\nconst Row *find(const char *id);\n"
           "/// The row whose id hashes to `hash` (as saved), or nullptr.\nconst Row *find(uint32_t hash);\n"
           "/// How many rows the table has (" + n + ").\nint count();\n"
           "/// The `index`th row in the file's order (0 to count() - 1).\nconst Row &at(int index);\n\n"
           "} // namespace " + table.name + "\n\n";
    return out;
}

std::string tableSource(const DataFolder &folder, size_t t)
{
    const DataTable &table = folder.tables[t];
    const size_t n = table.file.rows.size();
    const std::string count = std::to_string(n);
    std::string out = "namespace " + table.name + " {\n\n";
    if (n)
    {
        out += "const Row rows[" + count + "] = {\n";
        for (size_t r = 0; r < n; ++r)
        {
            out += "    {" + literal(table.file.rows[r].id) + ", " + hashLiteral(table.file.rows[r].id);
            for (size_t c = 0; c < table.file.columns.size(); ++c)
                out += ", " + cellCode(folder, t, r, c);
            out += "},\n";
        }
        out += "};\n\n"
               "const Row *find(uint32_t hash)\n{\n    for (const Row &row : rows)\n        if (row.hash == hash)\n"
               "            return &row;\n    return nullptr;\n}\n\n";
    }
    else
        out += "const Row *find(uint32_t) { return nullptr; }\n\n";
    out += "const Row *find(const char *id)\n{\n    const Row *row = find(::core::hashName(id));\n"
           "    return row && std::strcmp(row->id, id) == 0 ? row : nullptr;\n}\n\n"
           "int count() { return " + count + "; }\n\n";
    const std::string message = "\"tables::" + table.name + "::at(%d): the table has " + count + " rows\", index";
    out += n ? "const Row &at(int index)\n{\n    DL_ASSERT(index >= 0 && index < " + count + ", " + message +
                   ");\n    return rows[index];\n}\n\n"
             : "const Row &at(int index) { DL_PANIC(" + message + "); }\n\n";
    out += "} // namespace " + table.name + "\n\n";
    return out;
}

// The engine's item kinds from the items table: ItemDef's fields from its item columns, by name.
std::string itemRegistration(const DataFolder &folder, size_t t)
{
    const DataTableFile &file = folder.tables[t].file;
    if (file.rows.empty())
        return "";
    const auto [name, description, icon, max, tags] = itemColumns(file);
    std::string out = "// The engine's item kinds (duality/items/item_table.h), from the items table.\n"
                      "static const ItemDef dlItems[] = {\n";
    for (size_t r = 0; r < file.rows.size(); ++r)
    {
        const DataRow &row = file.rows[r];
        const auto text = [&](int c) { return c < 0 ? std::string() : row.cells[size_t(c)].text; };
        const auto number = [&](int c) { return c < 0 ? 0 : row.cells[size_t(c)].number; };
        const size_t tagCount = tags < 0 ? 0 : row.cells[size_t(tags)].tags.size();
        out += "    {" + literal(row.id) + ", " + hashLiteral(row.id) + ", " +
               literal(text(name).empty() ? row.id : text(name)) + ", " + literal(text(description)) + ", " +
               std::to_string(number(icon)) + ", " + std::to_string(number(max)) + ", " +
               (tagCount ? "tables::" + tagsArray(t, r, size_t(tags)) : std::string("nullptr")) + ", " +
               std::to_string(tagCount) + "},\n";
    }
    out += "};\nstatic items::TableRegistration dlItemTable{dlItems, " + std::to_string(file.rows.size()) + "};\n";
    return out;
}

// The engine's flags from the flags table: each row's id and its start (0 without a start column; a
// start column of the wrong type is a problem readDataFolder reports first).
std::string flagRegistration(const DataTableFile &file)
{
    if (file.rows.empty())
        return "";
    const int start = flagStartColumn(file);
    std::string out = "// The engine's flags (duality/flags/flag_table.h), from the flags table.\n"
                      "static const FlagDef dlFlags[] = {\n";
    for (const DataRow &row : file.rows)
        out += "    {" + literal(row.id) + ", " + hashLiteral(row.id) + ", " +
               std::to_string(start < 0 ? 0 : row.cells[size_t(start)].number) + "},\n";
    out += "};\nstatic flags::TableRegistration dlFlagTable{dlFlags, " + std::to_string(file.rows.size()) + "};\n";
    return out;
}

} // namespace

GeneratedTables tablesCode(const DataFolder &folder)
{
    GeneratedTables out;
    out.header = "// Generated by dlscene from the game's data/ folder: do not edit.\n"
                 "// Each table, data/NAME.json, is a namespace: tables::NAME::Row, a constant per row\n"
                 "// (tables::monsters::slime.hp) and find(id), find(hash), count(), at(index).\n"
                 "// site/internals/game-data.md, \"Data tables\".\n"
                 "#pragma once\n\n"
                 "#include \"duality/core/math/scalar/fixed.h\"\n#include \"duality/core/weighted_rows.h\"\n\n"
                 "#include <cstdint>\n#include <cstring>\n\n"
                 "namespace tables {\n\n"
                 "/// A `tags` cell: the names in it.\n"
                 "struct Tags\n{\n    const char *const *names;\n    int count;\n\n"
                 "    /// True if the cell holds `tag`.\n"
                 "    bool has(const char *tag) const\n    {\n        for (int i = 0; i < count; i++)\n"
                 "            if (std::strcmp(names[i], tag) == 0)\n                return true;\n"
                 "        return false;\n    }\n};\n\n";
    for (const DataTable &table : folder.tables)
        out.header += "namespace " + table.name + " { struct Row; }\n";
    out.header += folder.tables.empty() ? "" : "\n";
    for (const DataTable &table : folder.tables)
        out.header += tableHeader(table);
    out.header += "} // namespace tables\n";

    std::string &cpp = out.source.cpp;
    cpp = "// Generated by dlscene from the game's data/ folder: do not edit.\n"
          "#include \"tables.h\"\n\n"
          "#include \"duality/core/assert.h\"\n#include \"duality/core/hash.h\"\n";
    const DataTable *items = findTable(folder, ITEMS_TABLE);
    cpp += items ? "#include \"duality/items/item_table.h\"\n" : "";
    const DataTable *flagTable = findTable(folder, FLAGS_TABLE);
    cpp += flagTable ? "#include \"duality/flags/flag_table.h\"\n" : "";
    cpp += "\nnamespace tables {\n\n";
    std::string tags;
    for (size_t t = 0; t < folder.tables.size(); ++t)
        for (size_t r = 0; r < folder.tables[t].file.rows.size(); ++r)
            for (size_t c = 0; c < folder.tables[t].file.columns.size(); ++c)
            {
                const DataCell &cell = folder.tables[t].file.rows[r].cells[c];
                if (folder.tables[t].file.columns[c].type != ColumnType::Tags || cell.tags.empty())
                    continue;
                tags += "const char *const " + tagsArray(t, r, c) + "[] = {";
                for (size_t i = 0; i < cell.tags.size(); ++i)
                    tags += (i ? ", " : "") + literal(cell.tags[i]);
                tags += "};\n";
            }
    cpp += tags.empty() ? "" : tags + "\n";
    // Each weighted cell's choices point into its table's rows, declared in tables.h.
    std::string choices;
    for (size_t t = 0; t < folder.tables.size(); ++t)
        for (size_t r = 0; r < folder.tables[t].file.rows.size(); ++r)
            for (size_t c = 0; c < folder.tables[t].file.columns.size(); ++c)
            {
                const DataColumn &column = folder.tables[t].file.columns[c];
                const DataCell &cell = folder.tables[t].file.rows[r].cells[c];
                if (column.type != ColumnType::Weighted || cell.choices.empty())
                    continue;
                choices += "const ::WeightedRows<" + column.refTable + "::Row>::Choice " + choicesArray(t, r, c) + "[] = {";
                for (size_t i = 0; i < cell.choices.size(); ++i)
                    choices += std::string(i ? ", " : "") + "{" + rowPointer(folder, column.refTable, cell.choices[i].row) +
                               ", " + std::to_string(cell.choices[i].weight) + "}";
                choices += "};\n";
            }
    cpp += choices.empty() ? "" : choices + "\n";
    for (size_t t = 0; t < folder.tables.size(); ++t)
        cpp += tableSource(folder, t);
    cpp += "} // namespace tables\n";
    if (items)
        cpp += "\n" + itemRegistration(folder, size_t(items - folder.tables.data()));
    if (flagTable)
        cpp += "\n" + flagRegistration(flagTable->file);
    return out;
}

GeneratedTables makeTablesCode(const std::string &dataDir)
{
    DataFolder folder;
    std::vector<std::string> errors;
    if (!readDataFolder(dataDir, folder, errors))
    {
        GeneratedTables out;
        out.source.errors = errors;
        return out;
    }
    return tablesCode(folder);
}
