#include "duality/asset_pipeline/strings/string_table_builder.h"

#include "duality/asset_pipeline/fonts/latin1_text.h"
#include "duality/asset_pipeline/fonts/markup_baker.h"
#include "duality/asset_pipeline/project/text_file.h"
#include "duality/asset_pipeline/project/utf8_path.h"
#include "duality/core/hash.h"
#include "duality/translation/string_file.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>

namespace {

bool isKey(const std::string &s)
{
    if (s.empty() || s[0] < 'A' || s[0] > 'Z')
        return false;
    for (const char c : s)
        if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'))
            return false;
    return true;
}

// "en", "fr", "pt_BR": 2-3 lowercase letters, optionally '_' and 2 capitals.
bool isLanguageCode(const std::string &s)
{
    const size_t letters = s.find('_') == std::string::npos ? s.size() : s.find('_');
    if (letters < 2 || letters > 3)
        return false;
    for (size_t i = 0; i < letters; i++)
        if (s[i] < 'a' || s[i] > 'z')
            return false;
    if (letters == s.size())
        return true;
    return s.size() == letters + 3 && std::isupper(uint8_t(s[letters + 1])) && std::isupper(uint8_t(s[letters + 2]));
}

// CSV records: cells split at commas, quoted cells may hold commas, quotes ("") and line breaks.
// Each record notes the line it starts on.
struct Record
{
    std::vector<std::string> cells;
    int line;
};

bool readRecords(const std::string &csv, std::vector<Record> &records, std::string &error, int &errorLine)
{
    size_t i = 0;
    int line = 1;
    if (csv.compare(0, 3, "\xEF\xBB\xBF") == 0) // a byte order mark, as some spreadsheets save
        i = 3;
    while (i < csv.size())
    {
        Record r{{}, line};
        std::string cell;
        bool endOfRecord = false;
        while (!endOfRecord)
        {
            if (i < csv.size() && csv[i] == '"')
            {
                i++;
                while (true)
                {
                    if (i >= csv.size())
                    {
                        error = "a quoted cell has no closing quote";
                        errorLine = r.line;
                        return false;
                    }
                    if (csv[i] == '"' && i + 1 < csv.size() && csv[i + 1] == '"')
                    {
                        cell += '"';
                        i += 2;
                    }
                    else if (csv[i] == '"')
                    {
                        i++;
                        break;
                    }
                    else
                    {
                        if (csv[i] == '\n')
                            line++;
                        if (csv[i] != '\r')
                            cell += csv[i];
                        i++;
                    }
                }
            }
            while (i < csv.size() && csv[i] != ',' && csv[i] != '\n')
            {
                if (csv[i] != '\r')
                    cell += csv[i];
                i++;
            }
            r.cells.push_back(cell);
            cell.clear();
            if (i < csv.size() && csv[i] == ',')
                i++;
            else
            {
                endOfRecord = true;
                if (i < csv.size()) // '\n'
                {
                    i++;
                    line++;
                }
            }
        }
        const bool blank = r.cells.size() == 1 && r.cells[0].empty();
        if (!blank)
            records.push_back(r);
    }
    return true;
}

bool needsQuotes(const std::string &s)
{
    return s.find_first_of(",\"\n\r") != std::string::npos || (!s.empty() && (s.front() == ' ' || s.back() == ' '));
}

std::string csvCell(const std::string &s)
{
    if (!needsQuotes(s))
        return s;
    std::string out = "\"";
    for (const char c : s)
        out += c == '"' ? std::string("\"\"") : std::string(1, c);
    return out + "\"";
}

template <class T> void put(std::vector<uint8_t> &out, const T &value)
{
    const uint8_t *bytes = reinterpret_cast<const uint8_t *>(&value);
    out.insert(out.end(), bytes, bytes + sizeof value); // the DS and the PC are both little-endian
}

bool sameFile(const std::filesystem::path &path, const std::vector<uint8_t> &bytes)
{
    std::ifstream in(path, std::ios::binary);
    if (!in)
        return false;
    std::vector<uint8_t> old((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    return old == bytes;
}

} // namespace

bool looksLikeStringKey(const std::string &text) { return isKey(text) && text.find('_') != std::string::npos; }

bool parseStringTable(const std::string &csv, StringTable &out, std::vector<std::string> &errors,
                      const std::string &fileName)
{
    const size_t before = errors.size();
    auto fail = [&](int line, const std::string &message) {
        errors.push_back(fileName + ":" + std::to_string(line) + ": error: " + message);
    };
    out = StringTable{};
    std::vector<Record> records;
    std::string error;
    int errorLine = 0;
    if (!readRecords(csv, records, error, errorLine))
    {
        fail(errorLine, error);
        return false;
    }
    if (records.empty())
    {
        fail(1, "no header row: it starts \"key\", then a column per language (key,en,fr)");
        return false;
    }
    const Record &header = records[0];
    if (header.cells[0] != "key" || header.cells.size() < 2)
    {
        fail(header.line, "the header row starts \"key\", then a column per language (key,en,fr)");
        return false;
    }
    for (size_t c = 1; c < header.cells.size(); c++)
    {
        const std::string &code = header.cells[c];
        if (!isLanguageCode(code))
            fail(header.line, "\"" + code + "\" isn't a language code (two letters like en or fr, or pt_BR)");
        else if (std::find(out.languages.begin(), out.languages.end(), code) != out.languages.end())
            fail(header.line, "the language \"" + code + "\" has two columns");
        out.languages.push_back(code);
    }
    if (out.languages.size() > size_t(string_file::MAX_LANGUAGES))
        fail(header.line, "more than " + std::to_string(string_file::MAX_LANGUAGES) + " languages");

    std::map<std::string, int> seen;
    for (size_t r = 1; r < records.size(); r++)
    {
        const Record &rec = records[r];
        StringTable::Row row;
        row.key = rec.cells[0];
        row.line = rec.line;
        if (!isKey(row.key))
            fail(rec.line, "\"" + row.key + "\" isn't a key: capitals, digits and '_', starting with a capital");
        else if (auto it = seen.find(row.key); it != seen.end())
            fail(rec.line, "the key " + row.key + " is already on line " + std::to_string(it->second));
        else
            seen[row.key] = rec.line;
        if (rec.cells.size() > out.languages.size() + 1)
            fail(rec.line, row.key + " has more cells than there are languages");
        for (size_t c = 0; c < out.languages.size(); c++)
            row.texts.push_back(c + 1 < rec.cells.size() ? rec.cells[c + 1] : "");
        out.rows.push_back(row);
    }
    return errors.size() == before;
}

std::string stringTableCsv(const StringTable &table)
{
    std::string out = "key";
    for (const std::string &code : table.languages)
        out += "," + csvCell(code);
    out += "\n";
    for (const StringTable::Row &row : table.rows)
    {
        out += csvCell(row.key);
        for (size_t c = 0; c < table.languages.size(); c++)
            out += "," + csvCell(c < row.texts.size() ? row.texts[c] : "");
        out += "\n";
    }
    return out;
}

bool buildStringFiles(const StringTable &table, StringFiles &out, std::vector<std::string> &errors,
                      std::vector<std::string> &warnings, const std::string &fileName)
{
    const size_t before = errors.size();
    out = StringFiles{};
    const size_t languageCount = table.languages.size();
    if (languageCount == 0)
    {
        errors.push_back(fileName + ": error: no languages");
        return false;
    }

    // The keys in hash order, the order the DS searches; two keys of one hash can't both be found.
    std::vector<size_t> order(table.rows.size());
    for (size_t i = 0; i < order.size(); i++)
        order[i] = i;
    auto hashOf = [&](size_t i) { return core::hashName(table.rows[i].key.c_str()); };
    std::sort(order.begin(), order.end(), [&](size_t a, size_t b) { return hashOf(a) < hashOf(b); });
    for (size_t i = 1; i < order.size(); i++)
        if (hashOf(order[i]) == hashOf(order[i - 1]))
            errors.push_back(fileName + ":" + std::to_string(table.rows[order[i]].line) + ": error: the keys " +
                             table.rows[order[i - 1]].key + " and " + table.rows[order[i]].key +
                             " have the same hash (the DS finds a key by it): rename one");

    uint32_t largest = 0;
    for (size_t c = 0; c < languageCount; c++)
    {
        std::vector<uint8_t> bytes;
        string_file::StringTableHeader header{};
        std::memcpy(header.magic, string_file::TABLE_MAGIC, 4);
        header.version = string_file::VERSION;
        header.count = uint16_t(table.rows.size());
        put(bytes, header);
        std::string texts;
        std::vector<uint32_t> offsets;
        int missing = 0;
        for (const size_t i : order)
        {
            const StringTable::Row &row = table.rows[i];
            put(bytes, hashOf(i));
            std::string source = c < row.texts.size() ? row.texts[c] : "";
            if (source.empty() && c > 0)
            {
                source = row.texts.empty() ? "" : row.texts[0];
                missing++;
            }
            // Latin-1 first, then the markup: its codes' arguments may be any byte (not UTF-8).
            std::string baked, latin1, problem;
            if (!latin1FromUtf8(source, latin1, problem) || !bakeMarkup(latin1, baked, problem))
            {
                errors.push_back(fileName + ":" + std::to_string(row.line) + ": error: " + row.key + " (" +
                                 table.languages[c] + "): " + problem);
                continue;
            }
            offsets.push_back(uint32_t(texts.size()));
            texts += baked;
            texts += '\0';
        }
        for (const uint32_t o : offsets)
            put(bytes, o);
        if (texts.empty())
            texts += '\0'; // the DS checks the text ends in a NUL
        bytes.insert(bytes.end(), texts.begin(), texts.end());
        if (missing > 0)
            warnings.push_back(fileName + ": warning: " + table.languages[c] + " has no text for " +
                               std::to_string(missing) + " key" + (missing == 1 ? "" : "s") + ": they show " +
                               table.languages[0] + "'s");
        largest = std::max(largest, uint32_t(bytes.size()));
        out.tables.emplace_back(table.languages[c], std::move(bytes));
    }

    string_file::StringLanguagesHeader header{};
    std::memcpy(header.magic, string_file::LANGUAGES_MAGIC, 4);
    header.version = string_file::VERSION;
    header.count = uint16_t(languageCount);
    header.largestTable = largest;
    put(out.languages, header);
    for (const std::string &code : table.languages)
    {
        char cell[string_file::LANGUAGE_CODE_SIZE] = {};
        std::memcpy(cell, code.c_str(), std::min(code.size(), sizeof cell - 1));
        out.languages.insert(out.languages.end(), cell, cell + sizeof cell);
    }
    return errors.size() == before;
}

bool writeStringFiles(const std::string &csvPath, const std::string &outDir, std::vector<std::string> &errors,
                      std::vector<std::string> &warnings)
{
    namespace fs = std::filesystem;
    const fs::path dir = utf8Path(outDir);
    std::string csv;
    StringFiles files;
    if (readTextFile(csvPath, csv))
    {
        StringTable table;
        if (!parseStringTable(csv, table, errors, csvPath) || !buildStringFiles(table, files, errors, warnings, csvPath))
            return false;
    }
    std::error_code ec;
    // Languages no longer in the table, or the whole table gone, leave the ROM's files.
    std::vector<fs::path> stale;
    if (fs::is_directory(dir, ec))
        for (const fs::directory_entry &entry : fs::directory_iterator(dir, ec))
        {
            const std::string name = utf8Text(entry.path().filename());
            const bool kept = (name == "languages.bin" && !files.languages.empty()) ||
                              std::any_of(files.tables.begin(), files.tables.end(),
                                          [&](const auto &t) { return name == t.first + ".bin"; });
            if (!kept)
                stale.push_back(entry.path());
        }
    for (const fs::path &path : stale)
        fs::remove(path, ec);
    if (files.languages.empty())
        return true;
    fs::create_directories(dir, ec);
    auto write = [&](const std::string &name, const std::vector<uint8_t> &bytes) {
        const fs::path path = dir / utf8Path(name);
        if (sameFile(path, bytes))
            return;
        std::ofstream o(path, std::ios::binary);
        o.write(reinterpret_cast<const char *>(bytes.data()), std::streamsize(bytes.size()));
        if (!o)
            errors.push_back(utf8Text(path) + ": error: can't write it");
    };
    write("languages.bin", files.languages);
    for (const auto &[code, bytes] : files.tables)
        write(code + ".bin", bytes);
    return errors.empty();
}

std::vector<std::string> stringTableKeys(const std::string &csvPath, std::vector<std::string> &errors)
{
    std::string csv;
    StringTable table;
    std::vector<std::string> keys;
    if (!readTextFile(csvPath, csv) || !parseStringTable(csv, table, errors, csvPath))
        return keys;
    for (const StringTable::Row &row : table.rows)
        keys.push_back(row.key);
    std::sort(keys.begin(), keys.end());
    return keys;
}
