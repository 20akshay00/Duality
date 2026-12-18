// The string table's build side (asset_pipeline/strings/string_table_builder.h), the UTF-8 -> Latin-1
// step every text goes through (asset_pipeline/fonts/latin1_text.h), and the scene converter's check
// of Label text shaped like a key.

#include "duality/asset_pipeline/fonts/latin1_text.h"
#include "duality/asset_pipeline/scenes/scene_converter.h"
#include "duality/asset_pipeline/strings/string_table_builder.h"
#include "duality/core/hash.h"
#include "duality/render/text/markup_codes.h"
#include "duality/translation/string_file.h"
#include "tests/check.h"

#include <cstring>
#include <string>
#include <vector>

namespace {

bool contains(const std::vector<std::string> &lines, const std::string &part)
{
    for (const std::string &l : lines)
        if (l.find(part) != std::string::npos)
            return true;
    return false;
}

// The text a table file holds for a key: its hash looked up the way the DS does.
std::string textOf(const std::vector<uint8_t> &table, const char *key)
{
    string_file::StringTableHeader header;
    std::memcpy(&header, table.data(), sizeof header);
    const uint8_t *hashes = table.data() + sizeof header, *offsets = hashes + 4 * header.count;
    const char *texts = reinterpret_cast<const char *>(offsets + 4 * header.count);
    for (int i = 0; i < header.count; i++)
    {
        uint32_t hash, offset;
        std::memcpy(&hash, hashes + 4 * i, 4);
        std::memcpy(&offset, offsets + 4 * i, 4);
        if (hash == core::hashName(key))
            return texts + offset;
    }
    return "(none)";
}

} // namespace

TEST(latin1_from_utf8_keeps_accents_and_refuses_the_rest)
{
    std::string out, error;
    CHECK(latin1FromUtf8("Caf\xC3\xA9 \xC3\x9C", out, error) && out == "Caf\xE9 \xDC");
    CHECK(utf8FromLatin1(out) == "Caf\xC3\xA9 \xC3\x9C");
    CHECK(latin1FromUtf8("a\x01" "b", out, error) && out == "a\x01" "b"); // markup codes pass through
    CHECK(!latin1FromUtf8("\xE6\x97\xA5", out, error) && error.find("U+65E5") != std::string::npos); // 日
    CHECK(!latin1FromUtf8("\xE2\x80\x9Cq\xE2\x80\x9D", out, error) && error.find("U+201C") != std::string::npos);
    CHECK(!latin1FromUtf8("\xE9t\xE9", out, error) && error.find("isn't UTF-8") != std::string::npos); // Latin-1 bytes
}

TEST(string_table_csv_is_read_as_spreadsheets_write_it)
{
    const std::string csv = "\xEF\xBB\xBF" // a byte order mark
                            "key,en,fr\r\n"
                            "MENU_START,Start,Commencer\r\n"
                            "\r\n"
                            "GREETING,\"Hello, \"\"you\"\"\",\"Bonjour,\nvous\"\n"
                            "HUD_SCORE,Score: %d,\n";
    StringTable t;
    std::vector<std::string> errors;
    CHECK(parseStringTable(csv, t, errors) && errors.empty());
    CHECK((t.languages == std::vector<std::string>{"en", "fr"}));
    CHECK(t.rows.size() == 3 && t.rows[1].key == "GREETING" && t.rows[1].line == 4);
    CHECK(t.rows[1].texts[0] == "Hello, \"you\"" && t.rows[1].texts[1] == "Bonjour,\nvous");
    CHECK(t.rows[2].texts[1].empty() && t.rows[2].line == 6);

    // Written back, it reads the same.
    StringTable again;
    CHECK(parseStringTable(stringTableCsv(t), again, errors) && again.rows.size() == 3);
    CHECK(again.rows[1].texts == t.rows[1].texts && again.languages == t.languages);
}

TEST(string_table_csv_problems_name_the_line)
{
    StringTable t;
    std::vector<std::string> errors;
    CHECK(!parseStringTable("id,en\n", t, errors) && contains(errors, "strings.csv:1: error: the header row"));
    errors.clear();
    CHECK(!parseStringTable("key,english\n", t, errors) && contains(errors, "\"english\" isn't a language code"));
    errors.clear();
    CHECK(!parseStringTable("key,en\nmenu_start,Start\nA,x\nA,y\n", t, errors));
    CHECK(contains(errors, "strings.csv:2: error: \"menu_start\" isn't a key"));
    CHECK(contains(errors, "strings.csv:4: error: the key A is already on line 3"));
    errors.clear();
    CHECK(!parseStringTable("key,en\nA,\"open\n", t, errors) && contains(errors, "no closing quote"));
}

TEST(string_files_hold_latin1_baked_markup_and_fall_back_to_the_first_language)
{
    StringTable t;
    std::vector<std::string> errors, warnings;
    CHECK(parseStringTable("key,en,fr\n"
                           "MENU_START,Start,Commencer\n"
                           "CAFE,Cafe,Caf\xC3\xA9\n"
                           "INTRO,[color=gold]Hi[/color],\n",
                           t, errors));
    StringFiles files;
    CHECK(buildStringFiles(t, files, errors, warnings) && errors.empty());
    CHECK(contains(warnings, "fr has no text for 1 key: they show en's"));

    string_file::StringLanguagesHeader header;
    std::memcpy(&header, files.languages.data(), sizeof header);
    CHECK(std::memcmp(header.magic, "DLLG", 4) == 0 && header.count == 2);
    CHECK(files.languages.size() == sizeof header + 2 * string_file::LANGUAGE_CODE_SIZE);
    CHECK(std::strcmp(reinterpret_cast<const char *>(files.languages.data() + sizeof header + 8), "fr") == 0);
    CHECK(files.tables.size() == 2 && files.tables[1].first == "fr");
    CHECK(header.largestTable == std::max(files.tables[0].second.size(), files.tables[1].second.size()));

    const std::vector<uint8_t> &fr = files.tables[1].second;
    CHECK(textOf(fr, "MENU_START") == "Commencer" && textOf(fr, "CAFE") == "Caf\xE9");
    const std::string intro = textOf(fr, "INTRO"); // en's, with its markup baked into codes
    CHECK(intro.size() > 2 && intro.find('[') == std::string::npos && intro.find("Hi") != std::string::npos);
    CHECK(uint8_t(intro[0]) == uint8_t(markup::COLOR));

    // A character beyond Latin-1, or a bad tag, stops the build with the key and the language.
    CHECK(parseStringTable("key,en,ja\nTITLE,Title,\xE6\x97\xA5\n", t, errors));
    CHECK(!buildStringFiles(t, files, errors, warnings) && contains(errors, "strings.csv:2: error: TITLE (ja):"));
}

TEST(a_label_text_shaped_like_a_key_must_be_one)
{
    setStringKeys({"MENU_START", "MENU_QUIT"});
    auto scene = [](const char *type, const char *text) {
        return std::string(R"({ "nodes": [ { "name": "t", "type": ")") + type + R"(", "props": { "text": ")" + text +
               R"(" } } ] })";
    };
    CHECK(convertScene(scene("Label", "MENU_START")).ok());
    CHECK(convertScene(scene("Label", "Game over")).ok()); // not shaped like a key
    CHECK(convertScene(scene("Label", "HP")).ok());        // no '_': a word in capitals
    ConvertResult typo = convertScene(scene("RichTextLabel", "MENU_STRAT"));
    CHECK(!typo.ok() && contains(typo.errors, "\"MENU_STRAT\" looks like a key, but strings.csv has no such key"));

    // Accented text is written as Latin-1; a character beyond it is an error.
    CHECK(convertScene(scene("Label", "Caf\xC3\xA9")).ok());
    ConvertResult cjk = convertScene(scene("Label", "\xE6\x97\xA5"));
    CHECK(!cjk.ok() && contains(cjk.errors, "isn't a Latin-1 letter"));

    setStringKeys({}); // no table: nothing is checked
    CHECK(convertScene(scene("Label", "MENU_STRAT")).ok());
}
