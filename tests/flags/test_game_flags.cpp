// The flag table and GameFlags (duality/flags/, F15): a flag reads as its start until set, only flags
// away from their start take a slot, a full GameFlags panics rather than losing progress, and saving
// through DL_SAVE survives another size, a changed start and a flag gone from the table.

#include "duality/flags/game_flags.h"
#include "duality/save/save.h"
#include "tests/check.h"

#include <vector>

namespace {

const FlagDef TABLE[] = {
    {"boss_beaten", core::hashName("boss_beaten"), 0},
    {"door_open", core::hashName("door_open"), 1},
    {"smith_visits", core::hashName("smith_visits"), 0},
};

void useTable(int count = 3) { flags::setTable(TABLE, count); }

// What a generated tables::flags row looks like to GameFlags.
struct Row
{
    const char *id;
    uint32_t hash;
};
const Row smith_visits{"smith_visits", core::hashName("smith_visits")};

struct Small
{
    GameFlags<1> flags;
};
DL_SAVE(Small, flags)

struct Large
{
    GameFlags<8> flags;
};
DL_SAVE_AS(Large, "Small", flags) // the same save, a later version holding more

template <class T>
std::vector<uint8_t> encoded(const T &t)
{
    std::vector<uint8_t> out(DL_SAVE_BYTES);
    out.resize(size_t(save::encode(dlSaveType(&t), &t, out.data())));
    return out;
}

} // namespace

TEST(game_flags_read_their_start_until_set)
{
    useTable();
    CHECK(flags::count() == 3 && flags::find("door_open") == &TABLE[1] && !flags::find("nope"));
    GameFlags<4> f;
    CHECK(f.get("boss_beaten") == 0 && f.isSet("door_open") && f.changed() == 0);
    f.set("boss_beaten");
    f.set("door_open", false);
    CHECK(f.isSet("boss_beaten") && !f.isSet("door_open") && f.changed() == 2);
    f.set("door_open", 1); // back to its start: the slot goes
    CHECK(f.isSet("door_open") && f.changed() == 1);
    CHECK(f.add(smith_visits) == 1 && f.add(smith_visits, 2) == 3 && f.get(smith_visits) == 3);
    CHECK(f.add("smith_visits", -3) == 0 && f.changed() == 1);
    f.reset();
    CHECK(f.changed() == 0 && f.get("boss_beaten") == 0);
}

TEST(game_flags_count_their_changes)
{
    useTable();
    GameFlags<4> f;
    const uint32_t before = f.changes();
    f.set("boss_beaten", 0); // already its start
    CHECK(f.changes() == before);
    f.set("boss_beaten", 5);
    f.set("boss_beaten", 5);
    CHECK(f.changes() == before + 1);
}

TEST(game_flags_stop_when_full_and_on_unknown_flags)
{
    useTable();
    GameFlags<1> f;
    f.set("boss_beaten");
    f.set("boss_beaten", 2); // the same slot
    f.set("door_open", 1);   // its start: no slot needed
    CHECK_PANICS(f.set("smith_visits", 1));
    CHECK_PANICS(f.get("bos_beaten"));
}

TEST(game_flags_save_and_load_across_sizes)
{
    useTable();
    Large large;
    large.flags.set("boss_beaten");
    large.flags.set("door_open", 0);
    std::vector<uint8_t> bytes = encoded(large);

    Small small;
    CHECK(save::decode(dlSaveType(&small), &small, bytes.data(), int(bytes.size())) == save::Result::Loaded);
    CHECK(small.flags.changed() == 1 && small.flags.isSet("boss_beaten") && small.flags.isSet("door_open"));

    // A flag removed from the table drops; one whose saved value is now its start takes no slot.
    const FlagDef changed[] = {{"door_open", core::hashName("door_open"), 0}};
    flags::setTable(changed, 1);
    Large again;
    CHECK(save::decode(dlSaveType(&again), &again, bytes.data(), int(bytes.size())) == save::Result::Loaded);
    CHECK(again.flags.changed() == 0 && again.flags.get("door_open") == 0);
    useTable();
}
