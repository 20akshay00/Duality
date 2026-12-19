// items.json (item_table_file.h) and its converter (item_table_converter.h).

#include "duality/asset_pipeline/project/item_table_converter.h"
#include "duality/asset_pipeline/project/item_table_file.h"
#include "tests/check.h"

#include <string>
#include <vector>

namespace {
bool has(const std::string &text, const std::string &part) { return text.find(part) != std::string::npos; }

ItemEntry named(const char *id)
{
    ItemEntry item;
    item.id = id;
    return item;
}
} // namespace

TEST(item_table_file_reads_and_writes_back_the_same)
{
    const std::string text = "// the items\n{\n"
                             "  \"potion\": {\"name\":\"Potion\",\"description\":\"Heals \\\"20\\\".\",\"icon\":3,\"max\":99,"
                             "\"tags\":[\"consumable\"],\"data\":{\"heal\":20,\"price\":-1}},\n"
                             "  \"pebble\": {}\n}\n";
    ItemTableFile table;
    std::vector<std::string> errors;
    CHECK(readItemTableFile(text, table, errors));
    CHECK(errors.empty() && table.items.size() == 2);
    CHECK(table.items.size() == 2 && table.items[0].max == 99 && table.items[0].data.size() == 2 &&
          table.items[0].data[1].second == -1 && table.items[1].name.empty());
    CHECK(writeItemTableFile(table) == text);
}

TEST(item_table_file_reports_every_mistake)
{
    ItemTableFile table;
    std::vector<std::string> errors;
    CHECK(!readItemTableFile("{ \"bad id\": {}, \"a\": {\"max\": -1, \"cost\": 3, \"tags\": [\"x y\"],"
                             " \"data\": {\"p\": 1.5}}, \"b\": 4 }",
                             table, errors));
    CHECK(errors.size() == 6);
    CHECK(errors.size() == 6 && has(errors[0], "bad id") && has(errors[1], "max") && has(errors[2], "unknown field") &&
          has(errors[3], "tag") && has(errors[4], "data p") && has(errors[5], "b: an item is an object"));
}

TEST(item_ids_must_differ_by_hash)
{
    ItemTableFile table;
    table.items.push_back(named("potion"));
    CHECK(has(itemIdProblem(table, "potion"), "another item"));
    CHECK(itemIdProblem(table, "potion", 0).empty());
    // FNV-1a collisions exist; "costarring" and "liquid" are a known pair.
    table.items.push_back(named("costarring"));
    CHECK(has(itemIdProblem(table, "liquid"), "hashes like costarring"));
}

TEST(item_table_becomes_a_registration)
{
    ItemTableFile table;
    std::vector<std::string> errors;
    CHECK(readItemTableFile("{ \"potion\": {\"name\": \"Potion\", \"max\": 9, \"tags\": [\"heal\"],"
                            " \"data\": {\"price\": 30}}, \"key\": {} }",
                            table, errors));
    const std::string cpp = itemTableCpp(table);
    CHECK(has(cpp, "static const char *const dlTags0[] = {\"heal\"};"));
    CHECK(has(cpp, "static const ItemValue dlValues0[] = {{\"price\", 30}};"));
    CHECK(has(cpp, "{\"potion\", 0x"));
    CHECK(has(cpp, "\"Potion\", \"\", 0, 9, dlTags0, 1, dlValues0, 1},"));
    CHECK(has(cpp, "{\"key\", 0x") && has(cpp, "\"key\", \"\", 0, 0, nullptr, 0, nullptr, 0},")); // name: the id
    CHECK(has(cpp, "dlItemTable{dlItems, 2};"));
    CHECK(!has(itemTableCpp(ItemTableFile{}), "TableRegistration")); // no items: nothing registered
}
