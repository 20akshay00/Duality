// Tests for platform/os: name conversion, theme colours, the settings read at start.

#include "duality/platform/os.h"
#include "tests/check.h"
#include "tests/host_platform.h"

#include <cstring>

namespace {
bool same(const char *a, const char *b) { return std::strcmp(a, b) == 0; }
} // namespace

TEST(utf16_names_become_latin1)
{
    char out[os::OWNER_NAME_MAX + 1];
    const uint16_t plain[] = {'A', 'k', 'i'};
    CHECK(os::latin1FromUtf16(plain, 3, out, sizeof out) && same(out, "Aki"));

    const uint16_t accented[] = {'H', 0xE9, 'l', 0xE8, 'n', 'e', 0xDF}; // Hélèneß
    CHECK(os::latin1FromUtf16(accented, 7, out, sizeof out) && same(out, "H\xE9l\xE8ne\xDF"));

    const uint16_t japanese[] = {0x3042, 0x304D}; // あき: no ASCII form, so no name
    CHECK(!os::latin1FromUtf16(japanese, 2, out, sizeof out) && same(out, ""));

    const uint16_t stops[] = {'A', 0, 'B'}; // a 0 ends the name early
    CHECK(os::latin1FromUtf16(stops, 3, out, sizeof out) && same(out, "A"));

    char small[4];
    CHECK(os::latin1FromUtf16(plain, 3, small, 3) && same(small, "Ak")); // cut to capacity - 1
}

TEST(utf8_names_become_latin1)
{
    char out[os::OWNER_NAME_MAX + 1];
    CHECK(os::latin1FromUtf8("sam", out, sizeof out) && same(out, "sam"));
    CHECK(os::latin1FromUtf8("Jos\xC3\xA9", out, sizeof out) && same(out, "Jos\xE9"));  // José
    CHECK(!os::latin1FromUtf8("\xE3\x81\x82", out, sizeof out) && same(out, ""));      // あ
    CHECK(!os::latin1FromUtf8("A\xC3", out, sizeof out) && same(out, ""));             // cut short
    CHECK(!os::latin1FromUtf8("\x80", out, sizeof out) && same(out, ""));              // stray continuation
    CHECK(os::latin1FromUtf8("Bartholomew-Smith", out, sizeof out) && same(out, "Bartholome"));
}

TEST(theme_colours_are_the_firmware_ones)
{
    CHECK(os::themeColor(2) == Color::rgb(31, 0, 3));  // red
    CHECK(os::themeColor(7) == Color::rgb(0, 31, 0));  // green
    CHECK(os::themeColor(11) == Color::rgb(0, 11, 30)); // blue
    CHECK(os::themeColor(16 + 2) == os::themeColor(2)); // 4 bits
}

TEST(settings_are_read_once_at_start)
{
    host_platform::Console &c = host_platform::console();
    c.settings = {};
    std::strcpy(c.settings.name, "Mika");
    c.settings.language = os::Language::French;
    c.settings.theme = 2;
    c.settings.birthday = {4, 12};
    os::init();
    std::strcpy(c.settings.name, "Later"); // a change after start isn't seen

    CHECK(same(os::userName(), "Mika"));
    CHECK(os::language() == os::Language::French);
    CHECK(os::favouriteColor() == os::themeColor(2));
    CHECK(os::birthday().known() && os::birthday().month == 4 && os::birthday().day == 12);
    CHECK(os::sleepOnLid());
    CHECK(!os::isDSi());
    c.settings.dsi = true;
    os::init();
    CHECK(os::isDSi());

    c.time = {2026, 11, 25, 18, 30, 5, 3};
    CHECK(os::now().hour == 18 && os::now().weekday == 3);

    c.settings = {};
    os::init();
    CHECK(same(os::userName(), "") && !os::birthday().known());
}
