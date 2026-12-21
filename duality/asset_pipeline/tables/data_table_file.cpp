#include "duality/asset_pipeline/tables/data_table_file.h"

#include "duality/core/hash.h"
#include "third_party/nlohmann/json.hpp"

#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <set>

namespace {

using json = nlohmann::ordered_json;

// The comment lines before the opening brace, as written (trailing blank space trimmed).
std::string commentBefore(const std::string &text)
{
    const size_t brace = text.find('{');
    std::string before = text.substr(0, brace == std::string::npos ? 0 : brace);
    while (!before.empty() && std::isspace(static_cast<unsigned char>(before.back())))
        before.pop_back();
    return before.empty() ? "" : before + "\n";
}

// Names the generated code can't use: C++'s keywords and alternative tokens.
const std::set<std::string> &cppKeywords()
{
    static const std::set<std::string> words = {
        "alignas", "alignof", "and", "and_eq", "asm", "auto", "bitand", "bitor", "bool", "break", "case",
        "catch", "char", "char8_t", "char16_t", "char32_t", "class", "compl", "concept", "const", "consteval",
        "constexpr", "constinit", "const_cast", "continue", "co_await", "co_return", "co_yield", "decltype",
        "default", "delete", "do", "double", "dynamic_cast", "else", "enum", "explicit", "export", "extern",
        "false", "float", "for", "friend", "goto", "if", "inline", "int", "long", "mutable", "namespace",
        "new", "noexcept", "not", "not_eq", "nullptr", "operator", "or", "or_eq", "private", "protected",
        "public", "register", "reinterpret_cast", "requires", "return", "short", "signed", "sizeof",
        "static", "static_assert", "static_cast", "struct", "switch", "template", "this", "thread_local",
        "throw", "true", "try", "typedef", "typeid", "typename", "union", "unsigned", "using", "virtual",
        "void", "volatile", "wchar_t", "while", "xor", "xor_eq"};
    return words;
}

void readCell(const std::string &where, const DataColumn &column, const json &v, DataCell &cell,
              std::vector<std::string> &errors)
{
    switch (column.type)
    {
    case ColumnType::Int:
        if (!v.is_number_integer() || v.get<long long>() < INT32_MIN || v.get<long long>() > INT32_MAX)
            errors.push_back(where + " must be a whole number (32 bits)");
        else
            cell.number = int32_t(v.get<long long>());
        break;
    case ColumnType::Fx:
        if (!v.is_number() || !parseFx(v.dump(), cell.number))
            errors.push_back(where + " must be a number from -524288 to 524287.999");
        break;
    case ColumnType::Bool:
        if (!v.is_boolean())
            errors.push_back(where + " must be true or false");
        else
            cell.number = v.get<bool>() ? 1 : 0;
        break;
    case ColumnType::Text:
    case ColumnType::Ref:
        if (!v.is_string())
            errors.push_back(where + (column.type == ColumnType::Text ? " must be text" : " must be a row id of " + column.refTable + " (\"\" for none)"));
        else
            cell.text = v.get<std::string>();
        break;
    case ColumnType::Tags:
        if (!v.is_array())
            errors.push_back(where + " must be a list of names ([\"key\", \"quest\"])");
        else
            for (const json &t : v)
            {
                const std::string problem = t.is_string() ? tagProblem(t.get<std::string>()) : "not text";
                if (!problem.empty())
                    errors.push_back(where + ": tag " + t.dump() + ": " + problem);
                else
                    cell.tags.push_back(t.get<std::string>());
            }
        break;
    case ColumnType::Weighted:
    {
        const std::string shape = " must be a list of [row, weight] pairs ([[\"slime\", 3], [\"\", 1]]: \"\" for nothing)";
        if (!v.is_array())
        {
            errors.push_back(where + shape);
            break;
        }
        for (const json &pair : v)
        {
            if (!pair.is_array() || pair.size() != 2 || !pair[0].is_string() || !pair[1].is_number_integer() ||
                pair[1].get<long long>() < 1 || pair[1].get<long long>() > INT32_MAX)
            {
                errors.push_back(where + ": " + pair.dump() + ": each choice is [row, weight], the weight a whole number from 1");
                continue;
            }
            cell.choices.push_back({pair[0].get<std::string>(), int32_t(pair[1].get<long long>())});
        }
        const std::string problem = weightedChoicesProblem(cell.choices);
        if (!problem.empty())
            errors.push_back(where + ": " + problem);
        break;
    }
    }
}

json cellJson(const DataColumn &column, const DataCell &cell)
{
    switch (column.type)
    {
    case ColumnType::Int: return cell.number;
    case ColumnType::Fx: return std::stod(fxText(cell.number)); // the shortest decimal, which json prints as is
    case ColumnType::Bool: return cell.number != 0;
    case ColumnType::Text:
    case ColumnType::Ref: return cell.text;
    case ColumnType::Tags: return cell.tags;
    case ColumnType::Weighted:
    {
        json out = json::array();
        for (const WeightedChoice &choice : cell.choices)
            out.push_back(json::array({choice.row, choice.weight}));
        return out;
    }
    }
    return nullptr;
}

// JSON on one line with a space after each ':' and ',' ({"hp": 12, "tags": ["a", "b"]}), as people write it.
std::string oneLine(const json &v)
{
    std::string out;
    if (v.is_object())
    {
        for (const auto &[key, value] : v.items())
            out += (out.empty() ? "" : ", ") + json(key).dump() + ": " + oneLine(value);
        return "{" + out + "}";
    }
    if (v.is_array())
    {
        for (const json &e : v)
            out += (out.empty() ? "" : ", ") + oneLine(e);
        return "[" + out + "]";
    }
    return v.dump();
}

bool isDefault(const DataCell &cell)
{
    return cell.number == 0 && cell.text.empty() && cell.tags.empty() && cell.choices.empty();
}

} // namespace

std::string columnTypeText(const DataColumn &column)
{
    switch (column.type)
    {
    case ColumnType::Int: return "int";
    case ColumnType::Fx: return "fx";
    case ColumnType::Bool: return "bool";
    case ColumnType::Text: return "text";
    case ColumnType::Tags: return "tags";
    case ColumnType::Ref: return "ref " + column.refTable;
    case ColumnType::Weighted: return "weighted " + column.refTable;
    }
    return "";
}

bool parseColumnType(const std::string &text, DataColumn &column)
{
    static const std::pair<const char *, ColumnType> plain[] = {{"int", ColumnType::Int},   {"fx", ColumnType::Fx},
                                                                {"bool", ColumnType::Bool}, {"text", ColumnType::Text},
                                                                {"tags", ColumnType::Tags}};
    for (const auto &[name, type] : plain)
        if (text == name)
        {
            column.type = type;
            column.refTable.clear();
            return true;
        }
    for (const auto &[prefix, type] : {std::pair<std::string, ColumnType>{"ref ", ColumnType::Ref},
                                       std::pair<std::string, ColumnType>{"weighted ", ColumnType::Weighted}})
        if (text.rfind(prefix, 0) == 0 && identifierProblem(text.substr(prefix.size())).empty())
        {
            column.type = type;
            column.refTable = text.substr(prefix.size());
            return true;
        }
    return false;
}

std::string weightedChoicesProblem(const std::vector<WeightedChoice> &choices)
{
    int64_t total = 0;
    for (size_t i = 0; i < choices.size(); ++i)
    {
        const std::string name = choices[i].row.empty() ? "nothing" : "'" + choices[i].row + "'";
        if (choices[i].weight < 1)
            return name + "'s weight must be 1 or more";
        total += choices[i].weight;
        for (size_t j = 0; j < i; ++j)
            if (choices[j].row == choices[i].row)
                return name + " is named twice: add the weights into one";
    }
    return total > INT32_MAX ? "the weights add up past 2147483647" : "";
}

std::string identifierProblem(const std::string &name)
{
    if (name.empty())
        return "empty";
    if (!std::isalpha(static_cast<unsigned char>(name[0])))
        return "must start with a letter";
    for (char c : name)
        if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_')
            return "use letters, digits and '_' only";
    if (cppKeywords().count(name))
        return "a C++ keyword, which the generated code can't use";
    return "";
}

std::string tagProblem(const std::string &tag)
{
    if (tag.empty())
        return "empty";
    for (char c : tag)
        if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_')
            return "use letters, digits and '_' only";
    return "";
}

std::string rowIdProblem(const DataTableFile &table, const std::string &id, int except)
{
    std::string problem = identifierProblem(id);
    if (!problem.empty())
        return id + ": " + problem;
    if (id == "Row" || id == "rows" || id == "find" || id == "count" || id == "at")
        return id + ": the generated code names something else so: choose another id";
    const uint32_t hash = core::hashName(id.c_str());
    if (hash == 0)
        return id + ": its hash is 0, which saves use for none: choose another id";
    for (size_t i = 0; i < table.rows.size(); ++i)
    {
        if (int(i) == except)
            continue;
        if (table.rows[i].id == id)
            return id + ": another row has this id";
        if (core::hashName(table.rows[i].id.c_str()) == hash)
            return id + ": hashes like " + table.rows[i].id + " (saves couldn't tell them apart): choose another id";
    }
    return "";
}

std::string columnNameProblem(const DataTableFile &table, const std::string &name, int except)
{
    std::string problem = identifierProblem(name);
    if (!problem.empty())
        return "column " + name + ": " + problem;
    if (name == "id" || name == "hash")
        return "column " + name + ": every row has it already";
    for (size_t i = 0; i < table.columns.size(); ++i)
        if (int(i) != except && table.columns[i].name == name)
            return "column " + name + ": another column has this name";
    return "";
}

std::string fxText(int32_t raw)
{
    // raw / 4096 has at most 12 binary places, so some precision up to 17 digits always reads back.
    char text[40];
    for (int digits = 1; digits <= 17; ++digits)
    {
        std::snprintf(text, sizeof text, "%.*g", digits, double(raw) / 4096.0);
        int32_t back = 0;
        if (parseFx(text, back) && back == raw)
            break;
    }
    return text;
}

bool parseFx(const std::string &text, int32_t &raw)
{
    if (text.empty())
        return false;
    char *end = nullptr;
    const double value = std::strtod(text.c_str(), &end);
    if (end != text.c_str() + text.size() || !std::isfinite(value))
        return false;
    const double scaled = std::nearbyint(value * 4096.0);
    if (scaled < double(INT32_MIN) || scaled > double(INT32_MAX))
        return false;
    raw = int32_t(scaled);
    return true;
}

int columnIndex(const DataTableFile &table, const std::string &name)
{
    for (size_t i = 0; i < table.columns.size(); ++i)
        if (table.columns[i].name == name)
            return int(i);
    return -1;
}

int rowIndex(const DataTableFile &table, const std::string &id)
{
    for (size_t i = 0; i < table.rows.size(); ++i)
        if (table.rows[i].id == id)
            return int(i);
    return -1;
}

bool readDataTableFile(const std::string &text, DataTableFile &out, std::vector<std::string> &errors)
{
    out = DataTableFile{};
    json doc;
    try
    {
        doc = json::parse(text, nullptr, true, true); // allow comments
    }
    catch (const json::parse_error &e)
    {
        errors.push_back(std::string("not valid JSON: ") + e.what());
        return false;
    }
    if (!doc.is_object())
    {
        errors.push_back("the file must be one object: { \"columns\": { ... }, \"rows\": { ... } }");
        return false;
    }
    out.leadingComment = commentBefore(text);
    const size_t before = errors.size();
    for (const auto &[key, value] : doc.items())
        if (key != "columns" && key != "rows")
            errors.push_back("unknown field \"" + key + "\" (columns, rows)");

    if (doc.contains("columns"))
    {
        const json &columns = doc["columns"];
        if (!columns.is_object())
            errors.push_back("columns must be an object of name -> type ({ \"hp\": \"int\" })");
        else
            for (const auto &[name, type] : columns.items())
            {
                DataColumn column;
                column.name = name;
                const std::string problem = columnNameProblem(out, name);
                if (!problem.empty())
                    errors.push_back(problem);
                else if (!type.is_string() || !parseColumnType(type.get<std::string>(), column))
                    errors.push_back("column " + name + ": type " + type.dump() +
                                     " isn't one of int, fx, bool, text, tags, ref TABLE");
                else
                    out.columns.push_back(column);
            }
    }

    if (doc.contains("rows"))
    {
        const json &rows = doc["rows"];
        if (!rows.is_object())
            errors.push_back("rows must be an object of id -> cells ({ \"slime\": { \"hp\": 12 } })");
        else
            for (const auto &[id, cells] : rows.items())
            {
                const std::string problem = rowIdProblem(out, id);
                if (!problem.empty())
                {
                    errors.push_back(problem);
                    continue;
                }
                DataRow row;
                row.id = id;
                row.cells.resize(out.columns.size());
                if (!cells.is_object())
                    errors.push_back(id + ": a row is an object of cells ({ \"hp\": 12 })");
                else
                    for (const auto &[name, value] : cells.items())
                    {
                        const int c = columnIndex(out, name);
                        if (c < 0)
                            errors.push_back(id + ": no column \"" + name + "\" (add it to columns)");
                        else
                            readCell(id + ": " + name, out.columns[size_t(c)], value, row.cells[size_t(c)], errors);
                    }
                out.rows.push_back(row);
            }
    }
    return errors.size() == before;
}

std::string writeDataTableFile(const DataTableFile &table)
{
    json columns = json::object();
    for (const DataColumn &column : table.columns)
        columns[column.name] = columnTypeText(column);
    std::string out = table.leadingComment + "{\n  \"columns\": " + oneLine(columns) + ",\n  \"rows\": {";
    for (size_t i = 0; i < table.rows.size(); ++i)
    {
        const DataRow &row = table.rows[i];
        json cells = json::object();
        for (size_t c = 0; c < table.columns.size() && c < row.cells.size(); ++c)
            if (!isDefault(row.cells[c]))
                cells[table.columns[c].name] = cellJson(table.columns[c], row.cells[c]);
        // One line per row: a diff shows which row changed.
        out += std::string(i ? "," : "") + "\n    " + json(row.id).dump() + ": " + oneLine(cells);
    }
    out += table.rows.empty() ? "}\n}\n" : "\n  }\n}\n";
    return out;
}
