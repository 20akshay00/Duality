// The string table: a game's strings.csv -> one file per language in the ROM's files
// (duality/translation/string_file.h; docs/game-features-plan.md, F9). PC only; run by dlscene.
//
//     key,en,fr
//     MENU_START,Start,Commencer
//     HUD_SCORE,Score: %d,Score : %d
//     INTRO,"Hello, [color=gold]traveller[/color]","Bonjour, [color=gold]voyageur[/color]"
//
// The first row names the languages (codes like "en", "fr", "pt_BR"; the console's are ja, en, fr,
// de, it, es, zh, ko); the first language is the default. A key is capitals, digits and '_',
// starting with a capital. CSV as spreadsheets write it: a cell with a comma, quote or line break
// is quoted, a quote inside doubled. Text is UTF-8, kept as Latin-1 (fonts/latin1_text.h), with
// RichTextLabel markup baked (fonts/markup_baker.h). An empty cell takes the default language's
// text, with a warning.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

struct StringTable
{
    struct Row
    {
        std::string key;
        std::vector<std::string> texts; // one per language, as written (UTF-8, markup as tags)
        int line = 0;                   // where the row starts in the file, for messages
    };
    std::vector<std::string> languages;
    std::vector<Row> rows;
};

// strings.csv's text -> the table. Problems ("strings.csv:4: ...") go to `errors`.
bool parseStringTable(const std::string &csv, StringTable &out, std::vector<std::string> &errors,
                      const std::string &fileName = "strings.csv");
// The table as CSV text, the way parseStringTable reads it (the editor's Strings panel writes it).
std::string stringTableCsv(const StringTable &table);

// A key: capitals, digits and '_', starting with a capital ("MENU_START", "TITLE").
bool isStringKey(const std::string &text);
// A language code: 2-3 lowercase letters, then optionally '_' and 2 capitals ("en", "fr", "pt_BR").
bool isLanguageCode(const std::string &text);

// A text that could be a key: a capital, then capitals, digits and '_', with at least one '_'
// ("MENU_START"). The scene converter checks such Label text against the table.
bool looksLikeStringKey(const std::string &text);

// The ROM's files for a table: languages.bin and one CODE.bin per language.
struct StringFiles
{
    std::vector<uint8_t> languages;
    std::vector<std::pair<std::string, std::vector<uint8_t>>> tables; // {"fr", bytes}
};
bool buildStringFiles(const StringTable &table, StringFiles &out, std::vector<std::string> &errors,
                      std::vector<std::string> &warnings, const std::string &fileName = "strings.csv");

// dlscene's run: reads `csvPath` and writes its files into `outDir` (build/nitrofs/strings),
// removing languages no longer in it. No file at `csvPath`: the folder is emptied, and true.
bool writeStringFiles(const std::string &csvPath, const std::string &outDir, std::vector<std::string> &errors,
                      std::vector<std::string> &warnings);

// The keys of the table at `csvPath`, sorted (the scene run's check); empty if there's no such file.
std::vector<std::string> stringTableKeys(const std::string &csvPath, std::vector<std::string> &errors);
