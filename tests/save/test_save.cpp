// Save data (step 9a, docs/learning/save-data.html): every field type round trips; changed
// structs load older files by the version rules; damaged and foreign files are
// refused; a power cut after any step of a store leaves the old or the new save.

#include "duality/core/hash.h"
#include "duality/save/save.h"
#include "tests/check.h"
#include "tests/host_platform.h"

#include <cstring>
#include <string>
#include <vector>

namespace {

enum class Mode : uint8_t { Easy, Normal, Hard };

struct Everything
{
    int i = -5;
    uint32_t bits = 0xF00Du;
    int16_t small = -3;
    bool flag = true;
    Mode mode = Mode::Normal;
    fx12 speed = 1.5_fx;
    Vector2 place{-2, 3.25_fx};
    Color tint = Color::rgb(31, 0, 7);
    char name[8] = "PLAYER";
    uint8_t stars[4] = {1, 2, 3, 0};
    int16_t deltas[3] = {-1, 300, -32768};
    uint32_t masks[2] = {0xFFFFFFFFu, 7};
};
DL_SAVE(Everything, i, bits, small, flag, mode, speed, place, tint, name, stars, deltas, masks)

// Two versions of one save ("Progress" in the file), as a game would change it.
struct ProgressV1
{
    int best = 0;
    bool musicOn = true;
    uint8_t stars[4] = {};
    char name[8] = "PLAYER";
    int retired = 0;
};
DL_SAVE_AS(ProgressV1, "Progress", best, musicOn, stars, name, retired)

struct ProgressV2
{
    fx12 best = 0;              // retyped: the old record is skipped
    bool musicOn = false;
    uint8_t stars[6] = {9, 9, 9, 9, 9, 9}; // grown: 4 from the file, the rest keep 9
    char name[4] = "ABC";       // shrunk: cut, still terminated
    int games = 42;             // new: keeps its default
};
DL_SAVE_AS(ProgressV2, "Progress", best, musicOn, stars, name, games)

host_platform::Storage &card()
{
    host_platform::Storage &s = host_platform::storage();
    return s;
}

void freshCard()
{
    card() = {};
}

std::vector<uint8_t> encoded(const Everything &e)
{
    std::vector<uint8_t> out(DL_SAVE_BYTES);
    out.resize(size_t(save::encode(dlSaveType(&e), &e, out.data())));
    return out;
}

} // namespace

TEST(crc32_matches_the_standard_check_value)
{
    const char *text = "123456789";
    CHECK(core::crc32(reinterpret_cast<const uint8_t *>(text), 9) == 0xCBF43926u);
    // Chained calls give the CRC of the whole.
    uint32_t a = core::crc32(reinterpret_cast<const uint8_t *>(text), 4);
    CHECK(core::crc32(reinterpret_cast<const uint8_t *>(text) + 4, 5, a) == 0xCBF43926u);
}

TEST(every_field_type_round_trips)
{
    Everything a;
    a.i = 123456;
    a.bits = 0xDEADBEEFu;
    a.small = -300;
    a.flag = false;
    a.mode = Mode::Hard;
    a.speed = -0.25_fx;
    a.place = {7.5_fx, -1};
    a.tint = Color::rgb(1, 2, 3);
    std::strcpy(a.name, "AKIRA");
    a.stars[3] = 255;
    a.deltas[0] = -32768;
    a.masks[1] = 0x80000000u;

    std::vector<uint8_t> bytes = encoded(a);
    CHECK(int(bytes.size()) == save::detail::encodedBytes(dlSaveType(&a).fields, dlSaveType(&a).count));
    Everything b{};
    std::memset(b.name, 'x', sizeof b.name);
    CHECK(save::decode(dlSaveType(&b), &b, bytes.data(), int(bytes.size())) == save::Result::Loaded);
    CHECK(b.i == 123456 && b.bits == 0xDEADBEEFu && b.small == -300 && !b.flag && b.mode == Mode::Hard);
    CHECK(b.speed == -0.25_fx && b.place == Vector2(7.5_fx, -1) && b.tint == Color::rgb(1, 2, 3));
    CHECK(std::strcmp(b.name, "AKIRA") == 0 && b.name[7] == '\0');
    CHECK(b.stars[0] == 1 && b.stars[3] == 255);
    CHECK(b.deltas[0] == -32768 && b.deltas[1] == 300 && b.deltas[2] == -32768);
    CHECK(b.masks[0] == 0xFFFFFFFFu && b.masks[1] == 0x80000000u);
}

TEST(a_changed_struct_loads_an_older_file_by_the_rules)
{
    ProgressV1 v1;
    v1.best = 77;
    v1.musicOn = true;
    v1.stars[0] = 3; v1.stars[1] = 2; v1.stars[2] = 1; v1.stars[3] = 3;
    std::strcpy(v1.name, "LONGER!");
    std::vector<uint8_t> bytes(DL_SAVE_BYTES);
    bytes.resize(size_t(save::encode(dlSaveType(&v1), &v1, bytes.data())));

    ProgressV2 v2;
    CHECK(save::decode(dlSaveType(&v2), &v2, bytes.data(), int(bytes.size())) == save::Result::Loaded);
    CHECK(v2.best == 0);       // Int record, fx12 member: skipped
    CHECK(v2.musicOn);         // same type: loaded
    CHECK(v2.stars[0] == 3 && v2.stars[3] == 3 && v2.stars[4] == 9 && v2.stars[5] == 9);
    CHECK(std::strcmp(v2.name, "LON") == 0);
    CHECK(v2.games == 42);     // not in the file

    // And back: an older game loads a newer file.
    std::vector<uint8_t> newer(DL_SAVE_BYTES);
    v2.stars[0] = 1;
    newer.resize(size_t(save::encode(dlSaveType(&v2), &v2, newer.data())));
    ProgressV1 old;
    CHECK(save::decode(dlSaveType(&old), &old, newer.data(), int(newer.size())) == save::Result::Loaded);
    CHECK(old.stars[0] == 1 && old.stars[3] == 3 && old.retired == 0 && std::strcmp(old.name, "LON") == 0);
}

TEST(damaged_and_foreign_files_are_refused_untouched)
{
    Everything a;
    a.i = 99;
    const std::vector<uint8_t> good = encoded(a);
    Everything b;
    for (size_t at : {size_t(0), size_t(9), size_t(17), size_t(25), good.size() - 1})
    {
        std::vector<uint8_t> bad = good;
        bad[at] ^= 0x10; // one flipped bit anywhere
        CHECK(save::decode(dlSaveType(&b), &b, bad.data(), int(bad.size())) == save::Result::Corrupt);
    }
    CHECK(save::decode(dlSaveType(&b), &b, good.data(), int(good.size()) - 1) == save::Result::Corrupt); // cut short
    CHECK(save::decode(dlSaveType(&b), &b, good.data(), 3) == save::Result::Corrupt);
    ProgressV1 other;
    CHECK(save::decode(dlSaveType(&other), &other, good.data(), int(good.size())) == save::Result::Corrupt);
    CHECK(b.i == -5 && other.best == 0); // untouched
}

TEST(store_and_load_through_the_card)
{
    freshCard();
    Everything a;
    CHECK(save::load(a) == save::Result::Missing);
    a.i = 1;
    CHECK(save::store(a) == save::Result::Stored);
    CHECK(card().files.size() == 1 && card().files.count("save.sav"));
    a.i = 2;
    CHECK(save::store(a) == save::Result::Stored);
    CHECK(card().files.size() == 1);
    Everything b;
    CHECK(save::load(b) == save::Result::Loaded && b.i == 2);

    a.i = 3;
    CHECK(save::store(a, "slot2") == save::Result::Stored);
    CHECK(save::load(b, "slot2") == save::Result::Loaded && b.i == 3);
    CHECK(save::load(b) == save::Result::Loaded && b.i == 2);
    CHECK(save::erase("slot2") == save::Result::Erased && !card().files.count("slot2.sav"));
    CHECK(save::load(b, "slot2") == save::Result::Missing && b.i == 2);
}

TEST(a_power_cut_at_any_step_leaves_the_old_or_the_new_save)
{
    for (int cutAfter = 0; cutAfter < 8; cutAfter++)
    {
        freshCard();
        Everything a;
        a.i = 1;
        CHECK(save::store(a) == save::Result::Stored);
        // A stale backup from an even earlier interruption, to be sure it never wins.
        card().files["save.bak"] = encoded([] { Everything e; e.i = 0; return e; }());

        card().opsLeft = cutAfter;
        a.i = 2;
        const save::Result stored = save::store(a);
        const bool finished = !card().powerOff;
        card().powerOn();

        Everything b;
        b.i = -1;
        const save::Result loaded = save::load(b);
        CHECK(loaded == save::Result::Loaded || loaded == save::Result::Recovered);
        CHECK(b.i == 1 || b.i == 2);
        if (finished)
            CHECK(stored == save::Result::Stored);
        // Stored means the new save is in place, even if the power went while the
        // backup was being removed; a failed store leaves either.
        if (stored == save::Result::Stored)
            CHECK(b.i == 2);
        else
            CHECK(stored == save::Result::WriteFailed && !finished);
        // A complete new save beats the backup.
        if (card().files.count("save.tmp") && !card().files.count("save.sav") &&
            card().files["save.tmp"].size() == encoded(a).size())
            CHECK(b.i == 2);
        // The next store, with the power on, tidies up.
        CHECK(save::store(a) == save::Result::Stored);
        CHECK(card().files.size() == 1);
    }
}

TEST(a_damaged_save_falls_back_to_the_backup)
{
    freshCard();
    Everything a;
    a.i = 5;
    card().files["save.bak"] = encoded(a);
    a.i = 6;
    std::vector<uint8_t> bad = encoded(a);
    bad[30] ^= 1;
    card().files["save.sav"] = bad;
    Everything b;
    CHECK(save::load(b) == save::Result::Recovered && b.i == 5);
    card().files.erase("save.bak");
    CHECK(save::load(b) == save::Result::Corrupt && b.i == 5);
}

TEST(exists_and_copy_need_no_struct)
{
    freshCard();
    CHECK(!save::exists("save1") && save::copy("save1", "save2") == save::Result::Missing);
    Everything a;
    a.i = 7;
    CHECK(save::store(a, "save1") == save::Result::Stored);
    CHECK(save::exists("save1") && !save::exists("save2"));
    CHECK(save::copy("save1", "save1") == save::Result::Stored && card().files.size() == 1);

    // Over an older save, leaving no leftovers.
    ProgressV1 other;
    CHECK(save::store(other, "save2") == save::Result::Stored);
    CHECK(save::copy("save1", "save2") == save::Result::Stored);
    CHECK(card().files.size() == 2 && card().files["save1.sav"] == card().files["save2.sav"]);
    Everything b;
    CHECK(save::load(b, "save2") == save::Result::Loaded && b.i == 7);

    // The leftovers of a store cut short count as a save, and are what is copied.
    card().files["save3.bak"] = encoded(a);
    CHECK(save::exists("save3") && save::copy("save3", "save4") == save::Result::Stored && save::exists("save4"));

    // Damaged, or too long for any save: not a save, and not copied over a good one.
    card().files["save3.bak"][30] ^= 1;
    CHECK(!save::exists("save3") && save::copy("save3", "save2") == save::Result::Corrupt);
    card().files["save3.bak"] = std::vector<uint8_t>(DL_SAVE_BYTES + 100, 0);
    CHECK(!save::exists("save3") && save::exists("save2"));

    // A card that fails keeps the copy's target.
    a.i = 8;
    CHECK(save::store(a, "save1") == save::Result::Stored);
    card().opsLeft = 0;
    CHECK(save::copy("save1", "save2") == save::Result::WriteFailed);
    card().powerOn();
    CHECK(save::load(b, "save2") == save::Result::Loaded && b.i == 7);
    card().available = false;
    CHECK(!save::exists("save1") && save::copy("save1", "save2") == save::Result::Unavailable);
    freshCard();
}

TEST(without_storage_nothing_is_saved_and_nothing_panics)
{
    freshCard();
    card().available = false;
    Everything a;
    CHECK(!save::available());
    CHECK(save::load(a) == save::Result::Unavailable && a.i == -5);
    CHECK(save::store(a) == save::Result::Unavailable);
    CHECK(save::erase() == save::Result::Unavailable);
    freshCard();
}

TEST(a_full_card_keeps_the_previous_save)
{
    freshCard();
    Everything a;
    a.i = 1;
    CHECK(save::store(a) == save::Result::Stored);
    card().opsLeft = 0; // the first write fails, as on a full card
    card().powerOff = false;
    a.i = 2;
    CHECK(save::store(a) == save::Result::WriteFailed);
    card().powerOn();
    Everything b;
    CHECK(save::load(b) == save::Result::Loaded && b.i == 1);
}
