#include "editor/project/strings/string_sheet.h"

#include "duality/asset_pipeline/project/utf8_path.h"
#include "duality/translation/string_file.h"

#include <algorithm>
#include <fstream>
#include <sstream>

bool StringSheet::load(const std::string &path, std::vector<std::string> &errors)
{
    close();
    std::ifstream file(utf8Path(path), std::ios::binary);
    if (!file)
    {
        errors.push_back(path + ": can't read it");
        return false;
    }
    std::stringstream text;
    text << file.rdbuf();
    StringTable table;
    if (!parseStringTable(text.str(), table, errors, "strings.csv"))
        return false;
    path_ = path;
    table_ = std::move(table);
    changed();
    savedRevision_ = revision_;
    return true;
}

void StringSheet::create(const std::string &path)
{
    close();
    path_ = path;
    table_.languages = {"en"};
    changed(); // unsaved: save() writes it
}

void StringSheet::close()
{
    path_.clear();
    table_ = StringTable{};
    undo_.clear();
    redo_.clear();
    changed();
    savedRevision_ = revision_;
}

bool StringSheet::save(std::string &error)
{
    if (!isOpen() || !isDirty())
        return true;
    std::ofstream file(utf8Path(path_), std::ios::binary | std::ios::trunc);
    if (!(file << stringTableCsv(table_)) || !file.flush())
    {
        error = path_ + ": can't write it";
        return false;
    }
    savedRevision_ = revision_;
    return true;
}

int StringSheet::rowOf(const std::string &key) const
{
    for (size_t r = 0; r < table_.rows.size(); r++)
        if (table_.rows[r].key == key)
            return int(r);
    return -1;
}

std::string StringSheet::keyProblem(const std::string &key, int row) const
{
    if (!isStringKey(key))
        return "A key is capitals, digits and '_', starting with a capital (MENU_START)";
    const int at = rowOf(key);
    if (at >= 0 && at != row)
        return key + " is already a key";
    return "";
}

std::string StringSheet::languageProblem(const std::string &code) const
{
    if (!isLanguageCode(code))
        return "A language is a code like en, fr or pt_BR";
    if (std::find(table_.languages.begin(), table_.languages.end(), code) != table_.languages.end())
        return code + " is already a language";
    if (table_.languages.size() >= size_t(string_file::MAX_LANGUAGES))
        return "At most " + std::to_string(string_file::MAX_LANGUAGES) + " languages";
    return "";
}

void StringSheet::record(const std::string &label)
{
    undo_.push_back({table_, label});
    redo_.clear();
}

void StringSheet::setText(int row, int language, const std::string &text)
{
    std::string &cell = table_.rows[size_t(row)].texts[size_t(language)];
    if (cell == text)
        return;
    record("Edit " + table_.rows[size_t(row)].key);
    cell = text;
    changed();
}

int StringSheet::addKey(const std::string &key)
{
    record("Add " + key);
    StringTable::Row row;
    row.key = key;
    row.texts.resize(table_.languages.size());
    table_.rows.push_back(std::move(row));
    changed();
    return rowCount() - 1;
}

void StringSheet::renameKey(int row, const std::string &key)
{
    std::string &name = table_.rows[size_t(row)].key;
    if (name == key)
        return;
    record("Rename " + name);
    name = key;
    changed();
}

void StringSheet::removeKey(int row)
{
    record("Remove " + table_.rows[size_t(row)].key);
    table_.rows.erase(table_.rows.begin() + row);
    changed();
}

void StringSheet::addLanguage(const std::string &code)
{
    record("Add " + code);
    table_.languages.push_back(code);
    for (StringTable::Row &row : table_.rows)
        row.texts.resize(table_.languages.size());
    changed();
}

void StringSheet::removeLanguage(int language)
{
    if (languageCount() <= 1)
        return;
    record("Remove " + table_.languages[size_t(language)]);
    table_.languages.erase(table_.languages.begin() + language);
    for (StringTable::Row &row : table_.rows)
        row.texts.erase(row.texts.begin() + language);
    changed();
}

void StringSheet::undo()
{
    if (!canUndo())
        return;
    redo_.push_back({table_, undo_.back().label});
    table_ = std::move(undo_.back().table);
    undo_.pop_back();
    changed();
}

void StringSheet::redo()
{
    if (!canRedo())
        return;
    undo_.push_back({table_, redo_.back().label});
    table_ = std::move(redo_.back().table);
    redo_.pop_back();
    changed();
}
