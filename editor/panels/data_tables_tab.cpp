#include "editor/panels/data_tables_tab.h"

#include "duality/asset_pipeline/project/text_file.h"
#include "duality/asset_pipeline/project/utf8_path.h"
#include "duality/pc_tools/monitor/monitor_style.h"
#include "editor/widgets/text_input.h"
#include "imgui.h"
#include "imgui_internal.h" // GetActiveID: a field being typed in keeps its text

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace {

ImVec4 colour(ImU32 c) { return ImGui::ColorConvertU32ToFloat4(c); }

void problemLine(const std::string &text)
{
    ImGui::PushStyleColor(ImGuiCol_Text, colour(monitor_style::ERR));
    ImGui::TextWrapped("%s", text.c_str());
    ImGui::PopStyleColor();
}

std::string trimmed(const std::string &s)
{
    const size_t a = s.find_first_not_of(" \t"), b = s.find_last_not_of(" \t");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

std::string tagsText(const std::vector<std::string> &tags)
{
    std::string out;
    for (const std::string &t : tags)
        out += (out.empty() ? "" : ", ") + t;
    return out;
}

// "key, quest" -> the tags; a problem ("" if the text reads).
std::string readTags(const std::string &text, std::vector<std::string> &out)
{
    out.clear();
    std::stringstream in(text);
    std::string part;
    while (std::getline(in, part, ','))
    {
        const std::string t = trimmed(part);
        if (t.empty())
            continue;
        if (std::string p = tagProblem(t); !p.empty())
            return "tag \"" + t + "\": " + p;
        out.push_back(t);
    }
    return "";
}

// A text field over a value that changes only when typing ends (an id, an fx, tags): true then, with
// `draft` holding what was typed. Only one field is typed in at a time, so one draft serves them all.
bool typedText(const char *label, const std::string &shown, std::string &draft, const char *hint = nullptr)
{
    const bool active = ImGui::GetActiveID() == ImGui::GetID(label);
    std::string local = shown;
    textInput(label, active ? draft : local, 0, hint);
    if (ImGui::IsItemActivated())
        draft = local;
    return ImGui::IsItemDeactivatedAfterEdit();
}

// A weighted cell as the grid shows it: "slime 3, bat 2, - 1" ("-": nothing).
std::string weightedText(const std::vector<WeightedChoice> &choices)
{
    std::string out;
    for (const WeightedChoice &c : choices)
        out += (out.empty() ? "" : ", ") + (c.row.empty() ? std::string("-") : c.row) + " " + std::to_string(c.weight);
    return out;
}

// "slime 3, - 1" -> the choices; a problem ("" if the text reads). A row without a weight weighs 1.
// Whether the rows exist is the folder's check, shown under the grid like the build's.
std::string readWeighted(const std::string &text, std::vector<WeightedChoice> &out)
{
    out.clear();
    std::stringstream in(text);
    std::string part;
    while (std::getline(in, part, ','))
    {
        std::stringstream words(trimmed(part));
        std::string row, weight, extra;
        if (!(words >> row))
            continue;
        words >> weight >> extra;
        WeightedChoice choice{row == "-" ? "" : row, 1};
        if (!extra.empty() || (!weight.empty() && (weight.find_first_not_of("0123456789") != std::string::npos ||
                                                   weight.size() > 10 || std::stoll(weight) > INT32_MAX)))
            return "\"" + trimmed(part) + "\": write a row and a whole-number weight (slime 3; - 1 for nothing)";
        if (!weight.empty())
            choice.weight = int32_t(std::stoll(weight));
        out.push_back(choice);
    }
    return weightedChoicesProblem(out);
}

// The cell's consequence: each choice's chance of being picked.
std::string chancesText(const std::vector<WeightedChoice> &choices)
{
    int64_t total = 0;
    for (const WeightedChoice &c : choices)
        total += c.weight;
    if (total == 0)
        return "No choices: pick() always gives nothing.";
    std::string out = "pick() gives:";
    for (const WeightedChoice &c : choices)
    {
        char line[96];
        std::snprintf(line, sizeof line, "\n%5.1f%%  %s", 100.0 * double(c.weight) / double(total),
                      c.row.empty() ? "nothing" : c.row.c_str());
        out += line;
    }
    return out;
}

// The column types offered when adding one: the plain ones, then a ref to each table and a weighted
// choice among each table's rows.
std::vector<std::string> typeChoices(const DataFolder &data)
{
    std::vector<std::string> out = {"int", "fx", "bool", "text", "tags"};
    for (const DataTable &t : data.tables)
        out.push_back("ref " + t.name);
    for (const DataTable &t : data.tables)
        out.push_back("weighted " + t.name);
    return out;
}

// A cell kept across a change of its column's type where the meaning carries (int <-> fx), else the default.
DataCell convertedCell(const DataCell &cell, ColumnType from, ColumnType to)
{
    DataCell out;
    if (from == ColumnType::Int && to == ColumnType::Fx)
        out.number = int32_t(std::clamp<int64_t>(int64_t(cell.number) * 4096, INT32_MIN, INT32_MAX));
    else if (from == ColumnType::Fx && to == ColumnType::Int)
        out.number = cell.number / 4096;
    else if (from == to)
        out = cell;
    return out;
}

const char *TABLE_HELP =
    "The game's data: one table per file in data/ (monsters, skills, levels). Scripts read them through "
    "tables.h, which the build writes: tables::monsters::slime.hp, tables::monsters::find(\"bat\"). "
    "The items table (data/items.json) is also the engine's item kinds: its name, description, icon, max "
    "and tags columns are what bags and ink use. The flags table (data/flags.json) is the game's flags: "
    "each row is one, its start column (int or bool) its value until the game sets it; C++ and ink read "
    "and set them. Saves keep rows by id: changing an id drops that row from older saves.";

} // namespace

void DataTablesTab::open(const std::string &projectFolder)
{
    folder_ = projectFolder;
    data_ = DataFolder{};
    fileErrors_.clear();
    problem_.clear();
    newTable_.clear();
    newColumn_.clear();
    newRow_.clear();
    current_ = -1;
    std::error_code ec;
    const fs::path dir = utf8Path(folder_ + "/data");
    std::vector<fs::path> files;
    if (fs::is_directory(dir, ec))
        for (const fs::directory_entry &e : fs::directory_iterator(dir, ec))
            if (e.is_regular_file() && e.path().extension() == ".json")
                files.push_back(e.path());
    std::sort(files.begin(), files.end());
    for (const fs::path &file : files)
    {
        DataTable &table = data_.tables.emplace_back();
        table.name = utf8Text(file.stem());
        std::string text, error;
        std::vector<std::string> errors;
        if (!readTextFile(utf8Text(file), text))
            error = "can't read it";
        else if (!readDataTableFile(text, table.file, errors))
            error = errors.front();
        fileErrors_.push_back(error.empty() ? "" : "data/" + table.name + ".json: " + error);
    }
    dirty_.assign(data_.tables.size(), false);
    if (!data_.tables.empty())
        current_ = 0;
}

void DataTablesTab::draw(OutputLog &log)
{
    ImGui::TextWrapped("%s", TABLE_HELP);
    ImGui::Spacing();
    bool changed = false;
    drawTablePicker(changed);
    if (current_ >= 0 && current_ < int(data_.tables.size()))
    {
        if (!fileErrors_[size_t(current_)].empty())
        {
            problemLine(fileErrors_[size_t(current_)]);
            problemLine("Fix it in a text editor, then open this window again.");
        }
        else
        {
            DataTable &table = data_.tables[size_t(current_)];
            drawColumns(table, changed);
            drawRows(table, changed);
            if (changed)
                dirty_[size_t(current_)] = true;
        }
    }
    if (!problem_.empty())
        problemLine(problem_);
    for (const auto &[table, problem] : dataFolderProblems(data_))
        problemLine("data/" + table + ".json: " + problem);
    for (size_t t = 0; t < data_.tables.size(); ++t)
        if (dirty_[t])
        {
            save(data_.tables[t], log);
            dirty_[t] = false;
        }
}

void DataTablesTab::drawTablePicker(bool &changed)
{
    const float font = ImGui::GetFontSize();
    ImGui::SetNextItemWidth(font * 10);
    const char *shown = current_ >= 0 ? data_.tables[size_t(current_)].name.c_str() : "(no tables)";
    if (ImGui::BeginCombo("Table", shown))
    {
        for (size_t t = 0; t < data_.tables.size(); ++t)
            if (ImGui::Selectable(data_.tables[t].name.c_str(), int(t) == current_))
                current_ = int(t);
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(font * 8);
    const bool enter = textInput("##newtable", newTable_, ImGuiInputTextFlags_EnterReturnsTrue, "new table");
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
        ImGui::SetTooltip("Its name is its file's (data/NAME.json) and its C++ name (tables::NAME). "
                          "A table named items starts with the item columns; one named flags, with a start column.");
    ImGui::SameLine();
    if ((ImGui::Button("Add table") || enter) && !newTable_.empty())
    {
        problem_ = identifierProblem(newTable_);
        if (problem_.empty() && findTable(data_, newTable_))
            problem_ = "there is a table " + newTable_ + " already";
        if (!problem_.empty())
            problem_ = "table " + newTable_ + ": " + problem_;
        else
        {
            DataTable table;
            table.name = newTable_;
            if (newTable_ == ITEMS_TABLE)
                for (const char *type : {"name text", "description text", "icon int", "max int", "tags tags"})
                {
                    const std::string spec = type;
                    DataColumn &column = table.file.columns.emplace_back();
                    column.name = spec.substr(0, spec.find(' '));
                    parseColumnType(spec.substr(spec.find(' ') + 1), column);
                }
            else if (newTable_ == FLAGS_TABLE)
                table.file.columns.push_back({"start", ColumnType::Bool, ""});
            else
                table.file.columns.push_back({"name", ColumnType::Text, ""});
            // Kept in name order, as the build reads them.
            const auto at = std::lower_bound(data_.tables.begin(), data_.tables.end(), table.name,
                                             [](const DataTable &t, const std::string &n) { return t.name < n; });
            const size_t index = size_t(at - data_.tables.begin());
            data_.tables.insert(at, table);
            fileErrors_.insert(fileErrors_.begin() + long(index), "");
            dirty_.insert(dirty_.begin() + long(index), false);
            current_ = int(index);
            newTable_.clear();
            changed = true;
        }
    }
}

void DataTablesTab::drawColumns(DataTable &table, bool &changed)
{
    const float font = ImGui::GetFontSize();
    ImGui::SeparatorText("Columns");
    const std::vector<std::string> types = typeChoices(data_);
    int remove = -1;
    for (size_t c = 0; c < table.file.columns.size(); ++c)
    {
        DataColumn &column = table.file.columns[c];
        ImGui::PushID(int(c));
        ImGui::SetNextItemWidth(font * 8);
        if (typedText("##column", column.name, draft_) && draft_ != column.name)
        {
            problem_ = columnNameProblem(table.file, draft_, int(c));
            if (problem_.empty())
            {
                column.name = draft_;
                changed = true;
            }
        }
        ImGui::SameLine();
        ImGui::SetNextItemWidth(font * 8);
        const std::string typeText = columnTypeText(column);
        if (ImGui::BeginCombo("##type", typeText.c_str()))
        {
            for (const std::string &choice : types)
                if (ImGui::Selectable(choice.c_str(), choice == typeText) && choice != typeText)
                {
                    DataColumn next = column;
                    parseColumnType(choice, next);
                    for (DataRow &row : table.file.rows)
                        row.cells[c] = convertedCell(row.cells[c], column.type, next.type);
                    column = next;
                    changed = true;
                }
            ImGui::EndCombo();
        }
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
            ImGui::SetTooltip("int: a whole number. fx: a number with a fraction (fx12, steps of 1/4096). text: "
                              "shown to the player, or a strings.csv key. tags: names code checks (row.tags.has(\"x\")). "
                              "ref TABLE: a row of another table. weighted TABLE: rows of another table with "
                              "weights, one drawn at random by pick() (encounters, loot). Changing the type empties "
                              "the column, except between int and fx.");
        ImGui::SameLine();
        if (ImGui::SmallButton("Remove"))
            remove = int(c);
        ImGui::PopID();
    }
    if (remove >= 0)
    {
        table.file.columns.erase(table.file.columns.begin() + remove);
        for (DataRow &row : table.file.rows)
            row.cells.erase(row.cells.begin() + remove);
        changed = true;
    }
    ImGui::SetNextItemWidth(font * 8);
    const bool enter = textInput("##newcolumn", newColumn_, ImGuiInputTextFlags_EnterReturnsTrue, "new column");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(font * 8);
    newColumnType_ = std::clamp(newColumnType_, 0, int(types.size()) - 1);
    if (ImGui::BeginCombo("##newtype", types[size_t(newColumnType_)].c_str()))
    {
        for (size_t i = 0; i < types.size(); ++i)
            if (ImGui::Selectable(types[i].c_str(), int(i) == newColumnType_))
                newColumnType_ = int(i);
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    if ((ImGui::Button("Add column") || enter) && !newColumn_.empty())
    {
        problem_ = columnNameProblem(table.file, newColumn_);
        if (problem_.empty())
        {
            DataColumn column;
            column.name = newColumn_;
            parseColumnType(types[size_t(newColumnType_)], column);
            table.file.columns.push_back(column);
            for (DataRow &row : table.file.rows)
                row.cells.emplace_back();
            newColumn_.clear();
            changed = true;
        }
    }
}

bool DataTablesTab::drawCell(const DataColumn &column, DataCell &cell)
{
    ImGui::SetNextItemWidth(-1);
    switch (column.type)
    {
    case ColumnType::Int:
    {
        int value = cell.number;
        ImGui::InputInt("##cell", &value, 0, 0);
        if (ImGui::IsItemDeactivatedAfterEdit() && value != cell.number)
        {
            cell.number = value;
            return true;
        }
        return false;
    }
    case ColumnType::Fx:
        if (typedText("##cell", fxText(cell.number), draft_))
        {
            int32_t raw = 0;
            if (!parseFx(trimmed(draft_), raw))
            {
                problem_ = "\"" + draft_ + "\": not a number fx12 holds (-524288 to 524287.999)";
                return false;
            }
            cell.number = raw;
            return true;
        }
        return false;
    case ColumnType::Bool:
    {
        bool value = cell.number != 0;
        if (ImGui::Checkbox("##cell", &value))
        {
            cell.number = value ? 1 : 0;
            return true;
        }
        return false;
    }
    case ColumnType::Text:
        textInput("##cell", cell.text);
        return ImGui::IsItemDeactivatedAfterEdit();
    case ColumnType::Tags:
        if (typedText("##cell", tagsText(cell.tags), draft_, "key, quest"))
        {
            std::vector<std::string> tags;
            problem_ = readTags(draft_, tags);
            if (!problem_.empty())
                return false;
            cell.tags = tags;
            return true;
        }
        return false;
    case ColumnType::Ref:
    {
        const DataTable *target = findTable(data_, column.refTable);
        bool edited = false;
        if (ImGui::BeginCombo("##cell", cell.text.empty() ? "(none)" : cell.text.c_str()))
        {
            if (ImGui::Selectable("(none)", cell.text.empty()))
            {
                cell.text.clear();
                edited = true;
            }
            for (size_t r = 0; target && r < target->file.rows.size(); ++r)
                if (ImGui::Selectable(target->file.rows[r].id.c_str(), cell.text == target->file.rows[r].id))
                {
                    cell.text = target->file.rows[r].id;
                    edited = true;
                }
            ImGui::EndCombo();
        }
        return edited;
    }
    case ColumnType::Weighted:
    {
        bool edited = false;
        if (typedText("##cell", weightedText(cell.choices), draft_, "slime 3, - 1"))
        {
            std::vector<WeightedChoice> choices;
            problem_ = readWeighted(draft_, choices);
            if (problem_.empty())
            {
                cell.choices = choices;
                edited = true;
            }
        }
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
            ImGui::SetTooltip("%s\n\nRows of %s with whole-number weights; - is nothing.", chancesText(cell.choices).c_str(),
                              column.refTable.c_str());
        return edited;
    }
    }
    return false;
}

void DataTablesTab::drawRows(DataTable &table, bool &changed)
{
    const float font = ImGui::GetFontSize();
    ImGui::SeparatorText("Rows");
    const int columns = int(table.file.columns.size());
    const ImGuiTableFlags flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingFixedFit |
                                  ImGuiTableFlags_ScrollX | ImGuiTableFlags_ScrollY;
    int remove = -1;
    if (ImGui::BeginTable("##rows", columns + 2, flags, {0, font * 16}))
    {
        ImGui::TableSetupScrollFreeze(1, 1);
        ImGui::TableSetupColumn("id", ImGuiTableColumnFlags_WidthFixed, font * 7);
        for (const DataColumn &column : table.file.columns)
            ImGui::TableSetupColumn(column.name.c_str(), ImGuiTableColumnFlags_WidthFixed,
                                    font * (column.type == ColumnType::Bool ? 3 : column.type == ColumnType::Text || column.type == ColumnType::Weighted ? 10 : 6));
        ImGui::TableSetupColumn("##remove", ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableHeadersRow();
        for (size_t r = 0; r < table.file.rows.size(); ++r)
        {
            DataRow &row = table.file.rows[r];
            ImGui::PushID(int(r));
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::SetNextItemWidth(-1);
            if (typedText("##id", row.id, draft_) && draft_ != row.id)
            {
                problem_ = rowIdProblem(table.file, draft_, int(r));
                if (problem_.empty())
                {
                    renameRow(table, int(r), draft_);
                    changed = true;
                }
            }
            for (int c = 0; c < columns; ++c)
            {
                ImGui::TableNextColumn();
                ImGui::PushID(c);
                changed |= drawCell(table.file.columns[size_t(c)], row.cells[size_t(c)]);
                ImGui::PopID();
            }
            ImGui::TableNextColumn();
            if (ImGui::SmallButton("Remove"))
                remove = int(r);
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if (remove >= 0)
    {
        table.file.rows.erase(table.file.rows.begin() + remove);
        changed = true;
    }
    ImGui::SetNextItemWidth(font * 8);
    const bool enter = textInput("##newrow", newRow_, ImGuiInputTextFlags_EnterReturnsTrue, "new row id");
    ImGui::SameLine();
    if ((ImGui::Button("Add row") || enter) && !newRow_.empty())
    {
        problem_ = rowIdProblem(table.file, newRow_);
        if (problem_.empty())
        {
            DataRow row;
            row.id = newRow_;
            row.cells.resize(table.file.columns.size());
            table.file.rows.push_back(row);
            newRow_.clear();
            changed = true;
        }
    }
}

void DataTablesTab::renameRow(DataTable &table, int row, const std::string &id)
{
    const std::string old = table.file.rows[size_t(row)].id;
    table.file.rows[size_t(row)].id = id;
    for (size_t t = 0; t < data_.tables.size(); ++t)
    {
        DataTableFile &file = data_.tables[t].file;
        for (size_t c = 0; c < file.columns.size(); ++c)
            if ((file.columns[c].type == ColumnType::Ref || file.columns[c].type == ColumnType::Weighted) &&
                file.columns[c].refTable == table.name)
                for (DataRow &r : file.rows)
                {
                    if (r.cells[c].text == old)
                    {
                        r.cells[c].text = id;
                        dirty_[t] = true;
                    }
                    for (WeightedChoice &choice : r.cells[c].choices)
                        if (choice.row == old)
                        {
                            choice.row = id;
                            dirty_[t] = true;
                        }
                }
    }
}

void DataTablesTab::save(const DataTable &table, OutputLog &log)
{
    const std::string path = folder_ + "/data/" + table.name + ".json";
    const std::string text = writeDataTableFile(table.file);
    DataTableFile check;
    std::vector<std::string> errors;
    if (!readDataTableFile(text, check, errors))
    {
        problem_ = errors.front();
        return;
    }
    std::error_code ec;
    fs::create_directories(utf8Path(folder_ + "/data"), ec);
    std::ofstream out(utf8Path(path), std::ios::binary);
    out << text;
    if (!out)
        log.error("Couldn't write " + path);
    else
        log.info("Saved data/" + table.name + ".json (the game gets it at its next build)");
}
