#include "duality/asset_pipeline/tables/data_folder.h"

#include "duality/asset_pipeline/project/text_file.h"
#include "duality/asset_pipeline/project/utf8_path.h"

#include <algorithm>
#include <filesystem>

namespace fs = std::filesystem;

namespace {

// The item columns ItemDef holds: name -> (type, the largest value an int may have).
struct ItemColumn
{
    const char *name;
    ColumnType type;
    long long max;
};
constexpr ItemColumn ITEM_COLUMNS[] = {{"name", ColumnType::Text, 0},
                                       {"description", ColumnType::Text, 0},
                                       {"icon", ColumnType::Int, 65535},
                                       {"max", ColumnType::Int, 0x7fffffff},
                                       {"tags", ColumnType::Tags, 0}};

void itemProblems(const DataTable &table, std::vector<std::pair<std::string, std::string>> &out)
{
    for (const ItemColumn &item : ITEM_COLUMNS)
    {
        const int c = columnIndex(table.file, item.name);
        if (c < 0)
            continue;
        DataColumn wanted;
        wanted.type = item.type;
        if (table.file.columns[size_t(c)].type != item.type)
        {
            out.push_back({table.name, std::string("column ") + item.name + " must be " + columnTypeText(wanted) +
                                           " (items use it)"});
            continue;
        }
        if (item.type == ColumnType::Int)
            for (const DataRow &row : table.file.rows)
            {
                const int32_t v = row.cells[size_t(c)].number;
                if (v < 0 || v > item.max)
                    out.push_back({table.name, row.id + ": " + item.name + " must be from 0 to " + std::to_string(item.max)});
            }
    }
}

void flagProblems(const DataTable &table, std::vector<std::pair<std::string, std::string>> &out)
{
    const int c = columnIndex(table.file, "start");
    if (c >= 0 && table.file.columns[size_t(c)].type != ColumnType::Int &&
        table.file.columns[size_t(c)].type != ColumnType::Bool)
        out.push_back({table.name, "column start must be int or bool (a flag's value before the game sets it)"});
}

} // namespace

int flagStartColumn(const DataTableFile &flags) { return columnIndex(flags, "start"); }

ItemColumns itemColumns(const DataTableFile &items)
{
    return {columnIndex(items, "name"), columnIndex(items, "description"), columnIndex(items, "icon"),
            columnIndex(items, "max"), columnIndex(items, "tags")};
}

const DataTable *findTable(const DataFolder &folder, const std::string &name)
{
    for (const DataTable &t : folder.tables)
        if (t.name == name)
            return &t;
    return nullptr;
}

std::vector<std::pair<std::string, std::string>> dataFolderProblems(const DataFolder &folder)
{
    std::vector<std::pair<std::string, std::string>> out;
    for (const DataTable &table : folder.tables)
    {
        const std::string nameProblem = identifierProblem(table.name);
        if (!nameProblem.empty())
            out.push_back({table.name, "the file's name is the table's C++ name: " + nameProblem});
        else if (table.name == "Tags")
            out.push_back({table.name, "the generated code names something else so: rename the file"});
        for (size_t c = 0; c < table.file.columns.size(); ++c)
        {
            const DataColumn &column = table.file.columns[c];
            if (column.type != ColumnType::Ref && column.type != ColumnType::Weighted)
                continue;
            const DataTable *target = findTable(folder, column.refTable);
            if (!target)
            {
                out.push_back({table.name, "column " + column.name + ": no table " + column.refTable + " (data/" +
                                               column.refTable + ".json)"});
                continue;
            }
            for (const DataRow &row : table.file.rows)
            {
                std::vector<std::string> ids = {row.cells[c].text};
                for (const WeightedChoice &choice : row.cells[c].choices)
                    ids.push_back(choice.row);
                for (const std::string &id : ids)
                    if (!id.empty() && rowIndex(target->file, id) < 0)
                        out.push_back({table.name, row.id + ": " + column.name + ": " + column.refTable + " has no row '" + id + "'"});
            }
        }
        if (table.name == ITEMS_TABLE)
            itemProblems(table, out);
        if (table.name == FLAGS_TABLE)
            flagProblems(table, out);
    }
    return out;
}

bool readDataFolder(const std::string &dir, DataFolder &out, std::vector<std::string> &errors)
{
    out = DataFolder{};
    const size_t before = errors.size();
    std::error_code ec;
    if (dir.empty() || !fs::is_directory(utf8Path(dir), ec))
        return true;
    std::vector<fs::path> files;
    for (const fs::directory_entry &e : fs::directory_iterator(utf8Path(dir), ec))
        if (e.is_regular_file() && e.path().extension() == ".json")
            files.push_back(e.path());
    std::sort(files.begin(), files.end());
    for (const fs::path &file : files)
    {
        DataTable table;
        table.name = utf8Text(file.stem());
        const std::string shown = dir + "/" + table.name + ".json";
        std::string text;
        std::vector<std::string> problems;
        if (!readTextFile(utf8Text(file), text))
            errors.push_back(shown + ": error: can't read it");
        else if (!readDataTableFile(text, table.file, problems))
            for (const std::string &p : problems)
                errors.push_back(shown + ": error: " + p);
        out.tables.push_back(table);
    }
    for (const auto &[table, problem] : dataFolderProblems(out))
        errors.push_back(dir + "/" + table + ".json: error: " + problem);
    return errors.size() == before;
}
