// The item table and ItemBag (duality/items/): adding up to an item's max and the bag's capacity,
// removing, order, and saving through DL_SAVE, including a save from a bag of another size and
// an item gone from the table.

#include "duality/items/item_bag.h"
#include "duality/save/save.h"
#include "tests/check.h"

#include <vector>

namespace {

const char *const POTION_TAGS[] = {"consumable"};
const ItemValue POTION_VALUES[] = {{"heal", 20}, {"price", 30}};
const ItemDef TABLE[] = {
    {"potion", core::hashName("potion"), "Potion", "Heals 20 HP.", 3, 99, POTION_TAGS, 1, POTION_VALUES, 2},
    {"old_key", core::hashName("old_key"), "Old key", "", 7, 1, nullptr, 0, nullptr, 0},
    {"pebble", core::hashName("pebble"), "Pebble", "", 0, 0, nullptr, 0, nullptr, 0},
};

void useTable(int count = 3) { items::setTable(TABLE, count); }

struct Small
{
    ItemBag<2> items;
};
DL_SAVE(Small, items)

struct Large
{
    ItemBag<8> items;
    int coins = 0;
};
DL_SAVE_AS(Large, "Small", items, coins) // the same save, a later version with a larger bag

template <class T>
std::vector<uint8_t> encoded(const T &t)
{
    std::vector<uint8_t> out(DL_SAVE_BYTES);
    out.resize(size_t(save::encode(dlSaveType(&t), &t, out.data())));
    return out;
}

} // namespace

TEST(item_table_finds_items_and_their_data)
{
    useTable();
    CHECK(items::kindCount() == 3);
    const ItemDef *potion = items::find("potion");
    CHECK(potion && potion->icon == 3 && potion->hasTag("consumable") && !potion->hasTag("key"));
    CHECK(potion && potion->value("price") == 30 && potion->value("damage", -1) == -1);
    CHECK(items::find("sword") == nullptr);
    CHECK(&items::kindAt(1) == items::find(core::hashName("old_key")));
}

TEST(item_bag_adds_up_to_the_max_and_the_capacity)
{
    useTable();
    ItemBag<2> bag;
    CHECK(bag.add("potion", 98) == 98);
    CHECK(bag.add("potion", 5) == 1); // max 99
    CHECK(bag.count("potion") == 99);
    CHECK(bag.add("old_key") == 1 && bag.add("old_key") == 0); // max 1
    CHECK(bag.add("pebble") == 0);                              // two kinds already
    CHECK(bag.kinds() == 2 && bag.has("old_key") && !bag.has("pebble"));
    CHECK(bag.add("potion", 0) == 0 && bag.add("potion", -3) == 0);
}

TEST(item_bag_removes_and_keeps_the_order)
{
    useTable();
    ItemBag<4> bag;
    bag.add("pebble", 5);
    bag.add("potion", 2);
    bag.add("old_key");
    CHECK(bag.remove("pebble", 2) == 2 && bag.count("pebble") == 3);
    CHECK(bag.remove("pebble", 10) == 3); // takes what there is; the stack goes
    CHECK(bag.kinds() == 2);
    CHECK(&bag.itemAt(0) == items::find("potion") && bag.countAt(0) == 2);
    CHECK(&bag.itemAt(1) == items::find("old_key"));
    CHECK(bag.remove("pebble") == 0);
}

TEST(item_bag_counts_its_changes)
{
    useTable();
    ItemBag<2> bag;
    const uint32_t start = bag.changes();
    bag.add("potion");
    CHECK(bag.changes() == start + 1);
    bag.add("old_key");
    bag.add("old_key"); // nothing added: no change
    bag.remove("pebble");
    CHECK(bag.changes() == start + 2);
    bag.clear();
    CHECK(bag.changes() == start + 3 && bag.kinds() == 0);
}

TEST(item_bag_saves_and_loads_into_a_larger_bag)
{
    useTable();
    Small small;
    small.items.add("old_key");
    small.items.add("potion", 12);
    std::vector<uint8_t> bytes = encoded(small);

    Large large;
    CHECK(save::decode(dlSaveType(&large), &large, bytes.data(), int(bytes.size())) == save::Result::Loaded);
    CHECK(large.items.kinds() == 2 && large.items.count("old_key") == 1 && large.items.count("potion") == 12);
    CHECK(&large.items.itemAt(0) == items::find("old_key")); // the order kept
}

TEST(item_bag_drops_what_no_longer_fits_or_exists)
{
    useTable();
    Large large;
    large.items.add("pebble", 4);
    large.items.add("potion", 1);
    large.items.add("old_key", 1);
    std::vector<uint8_t> bytes = encoded(large);

    useTable(2); // pebble is gone from items.json
    Small small;
    CHECK(save::decode(dlSaveType(&small), &small, bytes.data(), int(bytes.size())) == save::Result::Loaded);
    CHECK(small.items.kinds() == 2 && small.items.count("potion") == 1 && small.items.count("old_key") == 1);
    useTable();
}

// A bag of any size through AnyItemBag (a story's item functions take one), and a copy that keeps
// its own stacks.
TEST(item_bag_works_through_any_item_bag_and_copies)
{
    useTable();
    Small small;
    AnyItemBag &any = small.items;
    CHECK(any.capacity() == 2);
    const uint32_t before = small.items.changes();
    CHECK(any.add("potion", 5) == 5);
    CHECK(any.add("old_key", 3) == 1); // its max
    CHECK(any.add("pebble") == 0);     // no room for a third kind
    CHECK(any.remove("potion", 2) == 2);
    CHECK(small.items.count("potion") == 3);
    CHECK(small.items.changes() == before + 3);

    ItemBag<2> copy = small.items;
    copy.add("potion", 1);
    CHECK(copy.count("potion") == 4 && small.items.count("potion") == 3);
    small.items = copy;
    CHECK(small.items.count("potion") == 4 && small.items.count("old_key") == 1);
}
