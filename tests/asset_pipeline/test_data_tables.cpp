// Data tables (asset_pipeline/tables/, F14): a table file read and written back as written, fx
// written as the shortest decimal, the names C++ can't use refused, references between tables and
// the items table's columns checked, and the generated tables.h and tables.cpp.

#include "duality/asset_pipeline/tables/tables_converter.h"
#include "tests/check.h"

#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace {

const char *MONSTERS = "// Monsters.\n"
                       "{\n"
                       "  \"columns\": {\"name\": \"text\", \"hp\": \"int\", \"speed\": \"fx\", \"boss\": \"bool\", "
                       "\"tags\": \"tags\", \"drop\": \"ref items\"},\n"
                       "  \"rows\": {\n"
                       "    \"slime\": {\"name\": \"Slime\", \"hp\": 12, \"speed\": 0.5, \"drop\": \"potion\"},\n"
                       "    \"bat\": {\"hp\": -3, \"speed\": 0.1, \"boss\": true, \"tags\": [\"flying\", \"night\"]}\n"
                       "  }\n"
                       "}\n";

const char *ITEMS = "{\n  \"columns\": {\"icon\": \"int\", \"heal\": \"int\"},\n"
                    "  \"rows\": {\n    \"potion\": {\"icon\": 3, \"heal\": 20}\n  }\n}\n";

std::vector<std::string> problems(const std::string &text)
{
    DataTableFile table;
    std::vector<std::string> errors;
    readDataTableFile(text, table, errors);
    return errors;
}

bool has(const std::string &text, const std::string &part) { return text.find(part) != std::string::npos; }

DataFolder folderOf(std::vector<std::pair<std::string, std::string>> files)
{
    DataFolder folder;
    for (const auto &[name, text] : files)
    {
        DataTable &t = folder.tables.emplace_back();
        t.name = name;
        std::vector<std::string> errors;
        CHECK(readDataTableFile(text, t.file, errors));
    }
    return folder;
}

} // namespace

TEST(data_table_reads_every_type_and_writes_it_back)
{
    DataTableFile table;
    std::vector<std::string> errors;
    CHECK(readDataTableFile(MONSTERS, table, errors) && errors.empty());
    CHECK(table.columns.size() == 6 && table.columns[5].type == ColumnType::Ref && table.columns[5].refTable == "items");
    CHECK(table.rows.size() == 2 && table.rows[0].id == "slime" && table.rows[1].id == "bat");
    CHECK(table.rows[0].cells[2].number == 2048); // 0.5 in 1/4096ths
    CHECK(table.rows[1].cells[2].number == 410);  // 0.1, rounded to the nearest
    CHECK(table.rows[1].cells[3].number == 1 && table.rows[1].cells[4].tags.size() == 2);
    CHECK(table.rows[1].cells[5].text.empty() && table.rows[1].cells[0].text.empty()); // left out: none, ""
    CHECK(writeDataTableFile(table) == MONSTERS); // the comment kept, defaults left out, 0.1 still 0.1
}

TEST(data_table_fx_text_is_the_shortest_that_reads_back)
{
    CHECK(fxText(2048) == "0.5" && fxText(-4096) == "-1" && fxText(410) == "0.1" && fxText(1) == "0.0002");
    for (int32_t raw : {1, 3, 410, 4095, -12345, 2147483647})
    {
        int32_t back = 0;
        CHECK(parseFx(fxText(raw), back) && back == raw);
    }
    int32_t raw = 0;
    CHECK(!parseFx("600000", raw) && !parseFx("1x", raw) && !parseFx("", raw));
}

TEST(data_table_refuses_names_cpp_cant_use)
{
    CHECK(problems("{\"rows\": {\"1up\": {}}}").size() == 1);   // starts with a digit
    CHECK(problems("{\"rows\": {\"class\": {}}}").size() == 1); // a keyword
    CHECK(problems("{\"rows\": {\"rows\": {}}}").size() == 1);  // the namespace's own
    CHECK(problems("{\"rows\": {\"a\": {}, \"a2\": {}}}").empty());
    CHECK(problems("{\"columns\": {\"id\": \"int\"}}").size() == 1);
    CHECK(problems("{\"columns\": {\"hp\": \"float\"}}").size() == 1);
    CHECK(problems("{\"columns\": {\"hp\": \"int\"}, \"rows\": {\"a\": {\"mp\": 1}}}").size() == 1);
    CHECK(problems("{\"columns\": {\"hp\": \"int\"}, \"rows\": {\"a\": {\"hp\": 1.5}}}").size() == 1);
    CHECK(problems("{\"columns\": {\"t\": \"tags\"}, \"rows\": {\"a\": {\"t\": [\"no space\"]}}}").size() == 1);
}

TEST(data_folder_checks_references_and_the_item_columns)
{
    DataFolder folder = folderOf({{"items", ITEMS}, {"monsters", MONSTERS}});
    CHECK(dataFolderProblems(folder).empty());

    folder.tables[1].file.rows[0].cells[5].text = "potoin";
    auto found = dataFolderProblems(folder);
    CHECK(found.size() == 1 && found[0].first == "monsters" && found[0].second == "slime: drop: items has no row 'potoin'");

    DataFolder noItems = folderOf({{"monsters", MONSTERS}});
    found = dataFolderProblems(noItems);
    CHECK(found.size() == 1 && has(found[0].second, "no table items"));

    DataFolder badItems = folderOf({{"items", "{\"columns\": {\"icon\": \"text\", \"max\": \"int\"}, "
                                              "\"rows\": {\"a\": {\"max\": -1}}}"}});
    found = dataFolderProblems(badItems);
    CHECK(found.size() == 2 && found[0].second == "column icon must be int (items use it)" &&
          found[1].second == "a: max must be from 0 to 2147483647");
}

TEST(data_tables_generate_typed_rows_and_the_items)
{
    const GeneratedTables code = tablesCode(folderOf({{"items", ITEMS}, {"monsters", MONSTERS}}));
    CHECK(code.source.ok());
    const std::string &h = code.header, &cpp = code.source.cpp;
    CHECK(has(h, "namespace items { struct Row; }\nnamespace monsters { struct Row; }\n"));
    CHECK(has(h, "    ::fx12 speed; ///< fx\n") && has(h, "    const items::Row *drop; ///< ref items\n"));
    CHECK(has(h, "extern const Row rows[2];\ninline const Row &slime = rows[0];\ninline const Row &bat = rows[1];\n"));
    CHECK(has(cpp, "{\"slime\", 0x"));
    CHECK(has(cpp, "\"Slime\", 12, ::fx12::fromRaw(2048), false, {nullptr, 0}, &items::rows[0]},"));
    CHECK(has(cpp, "-3, ::fx12::fromRaw(410), true, {dlTags1_1_4, 2}, nullptr},"));
    CHECK(has(cpp, "const char *const dlTags1_1_4[] = {\"flying\", \"night\"};"));
    // The items table also registers the engine's kinds: no name column, so the id is the name.
    CHECK(has(cpp, "{\"potion\", 0x") && has(cpp, "\"potion\", \"\", 3, 0, nullptr, 0},"));
    CHECK(has(cpp, "static items::TableRegistration dlItemTable{dlItems, 1};"));

    const GeneratedTables none = tablesCode(DataFolder{});
    CHECK(none.source.ok() && !has(none.source.cpp, "ItemDef") && !has(none.source.cpp, "FlagDef") &&
          has(none.header, "namespace tables {"));
}

// F14b: a weighted column holds [row, weight] pairs, "" for nothing; written back as read, checked
// (weights from 1, no row twice, rows that exist) and generated as a WeightedRows over the rows.
const char *AREAS = "{\n  \"columns\": {\"encounters\": \"weighted monsters\"},\n"
                    "  \"rows\": {\n    \"meadow\": {\"encounters\": [[\"slime\", 3], [\"\", 1], [\"bat\", 2]]},\n"
                    "    \"town\": {}\n  }\n}\n";

TEST(data_tables_weighted_columns_read_check_and_generate)
{
    DataTableFile areas;
    std::vector<std::string> errors;
    CHECK(readDataTableFile(AREAS, areas, errors) && errors.empty());
    CHECK(areas.columns[0].type == ColumnType::Weighted && areas.columns[0].refTable == "monsters");
    CHECK((areas.rows[0].cells[0].choices == std::vector<WeightedChoice>{{"slime", 3}, {"", 1}, {"bat", 2}}));
    CHECK(writeDataTableFile(areas) == AREAS);

    const std::string column = "{\"columns\": {\"e\": \"weighted monsters\"}, \"rows\": {\"a\": {\"e\": ";
    CHECK(problems(column + "[[\"slime\", 0]]}}}").size() == 1);
    CHECK(problems(column + "[[\"slime\", 1.5]]}}}").size() == 1);
    CHECK(problems(column + "[\"slime\"]}}}").size() == 1);
    const auto twice = problems(column + "[[\"slime\", 1], [\"slime\", 2]]}}}");
    CHECK(twice.size() == 1 && twice[0] == "a: e: 'slime' is named twice: add the weights into one");
    const auto past = problems(column + "[[\"slime\", 2147483647], [\"\", 1]]}}}");
    CHECK(past.size() == 1 && has(past[0], "past 2147483647"));

    DataFolder folder = folderOf({{"items", ITEMS}, {"monsters", MONSTERS}, {"areas", AREAS}});
    CHECK(dataFolderProblems(folder).empty());
    folder.tables[2].file.rows[0].cells[0].choices[2].row = "bta";
    auto found = dataFolderProblems(folder);
    CHECK(found.size() == 1 && found[0].second == "meadow: encounters: monsters has no row 'bta'");

    const GeneratedTables code = tablesCode(folderOf({{"items", ITEMS}, {"monsters", MONSTERS}, {"areas", AREAS}}));
    CHECK(code.source.ok());
    CHECK(has(code.header, "#include \"duality/core/weighted_rows.h\""));
    CHECK(has(code.header, "    ::WeightedRows<monsters::Row> encounters; ///< weighted monsters\n"));
    CHECK(has(code.source.cpp, "const ::WeightedRows<monsters::Row>::Choice dlChoices2_0_0[] = "
                               "{{&monsters::rows[0], 3}, {nullptr, 1}, {&monsters::rows[1], 2}};"));
    CHECK(has(code.source.cpp, "{dlChoices2_0_0, 3, 6}},") && has(code.source.cpp, "{nullptr, 0, 0}},"));
}

// F15: data/flags.json's rows are the engine's flags; its start column (int or bool) their start.
TEST(data_tables_register_the_flags_and_check_their_start)
{
    const char *flagsJson = "{\"columns\": {\"start\": \"bool\", \"note\": \"text\"},\n"
                            " \"rows\": {\"boss_beaten\": {}, \"door_open\": {\"start\": true}}}";
    DataFolder folder = folderOf({{"flags", flagsJson}});
    CHECK(dataFolderProblems(folder).empty());
    const GeneratedTables code = tablesCode(folder);
    CHECK(code.source.ok());
    CHECK(has(code.source.cpp, "#include \"duality/flags/flag_table.h\""));
    CHECK(has(code.source.cpp, "{\"boss_beaten\", 0x") && has(code.source.cpp, "u, 0},\n    {\"door_open\", 0x"));
    CHECK(has(code.source.cpp, "u, 1},\n};\nstatic flags::TableRegistration dlFlagTable{dlFlags, 2};"));
    CHECK(has(code.header, "inline const Row &boss_beaten = rows[0];"));

    // No start column: every flag starts at 0.
    const GeneratedTables plain = tablesCode(folderOf({{"flags", "{\"rows\": {\"met_smith\": {}}}"}}));
    CHECK(has(plain.source.cpp, "u, 0},\n};\nstatic flags::TableRegistration dlFlagTable{dlFlags, 1};"));

    const auto found = dataFolderProblems(folderOf({{"flags", "{\"columns\": {\"start\": \"text\"}}"}}));
    CHECK(found.size() == 1 && found[0].first == "flags" && has(found[0].second, "column start must be int or bool"));
}

TEST(data_tables_run_reports_each_file)
{
    const fs::path root = fs::temp_directory_path() / "dl_data_tables";
    fs::remove_all(root);
    fs::create_directories(root);
    std::ofstream(root / "monsters.json", std::ios::binary) << MONSTERS;
    std::ofstream(root / "class.json", std::ios::binary) << "{}";
    const GeneratedTables code = makeTablesCode(root.generic_string());
    const std::string dir = root.generic_string();
    CHECK(code.source.errors.size() == 2);
    CHECK(code.source.errors.size() == 2 && code.source.errors[0] == dir + "/class.json: error: the file's name is "
                                                                       "the table's C++ name: a C++ keyword, which the "
                                                                       "generated code can't use");
    CHECK(code.source.errors.size() == 2 && has(code.source.errors[1], "monsters.json: error: column drop: no table items"));
    CHECK(makeTablesCode((root / "missing").generic_string()).source.ok()); // no folder: no tables
    fs::remove_all(root);
}
