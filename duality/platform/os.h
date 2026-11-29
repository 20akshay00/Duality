// The console itself: the date and time, its owner's settings, and sleeping when
// the lid closes (Godot's Time and OS singletons, the parts a DS has).
//
//     os::DateTime t = os::now();               // t.hour, t.weekday, ...
//     if (!*progress.name) copy(os::userName()) // the owner's name, from the console's settings
//
// DS / DSi: the real-time clock and the firmware's user settings. PC host: the
// computer's clock, the account's name and the locale. The settings are read once,
// at start-up (app::run), so these calls are plain lookups.
//
// The lid: on the frame it closes, every node's onPaused() runs (node.h); after that
// frame the console sleeps until the lid opens, and then every node's onResumed()
// runs. Sleep only starts between frames, so it never cuts a save in half. A game
// that keeps running with the lid shut (music) calls os::setSleepOnLid(false); it
// still gets onPaused() / onResumed(). PC host: F3 is the lid.

#pragma once

#include "duality/core/color.h"

#include <cstdint>

namespace os {

struct DateTime
{
    int year = 2000;
    int month = 1; // 1-12
    int day = 1;   // 1-31
    int hour = 0, minute = 0, second = 0;
    int weekday = 6; // 0 = Sunday .. 6 = Saturday (1 January 2000 was a Saturday)
};

// The console's clock (the DS keeps no time zone: it is whatever its owner set).
DateTime now();

enum class Language : uint8_t
{
    Japanese, English, French, German, Italian, Spanish, Chinese, Korean,
};

struct Birthday
{
    int month = 0, day = 0; // 0 when unknown
    bool known() const { return month != 0; }
};

// The owner's name (at most 10 characters). Accented Latin letters lose their
// accents (the fonts are ASCII); "" when unset or when the name has other characters
// (a Japanese name, say): fall back to a name of the game's own.
const char *userName();
Language language();
Color favouriteColor(); // one of the 16 theme colours of the DS's settings
Birthday birthday();

// Sleep when the lid closes (the default), or keep running.
void setSleepOnLid(bool sleep);
bool sleepOnLid();

// True on a DSi running the game in DSi mode: the CPU at 134 MHz (twice the DS's) and 16 MB
// of RAM. A game whose project.json says "console": "DSi" only runs there; one for the DS
// (the default) runs on both, sized for the DS, and only runs faster on a DSi. PC host: true
// when the game is built for the DSi.
bool isDSi();

// The battery: its level, 0-15 (a DSi measures it; a DS only knows high or low, given as 15 and
// 3), and whether the charger is in. Asked of the console at most once a second (it's a round
// trip to the ARM7), so call it as often as you like. PC host: the computer's battery, or the
// level chosen in the resource monitor.
struct Battery
{
    int level = 15;
    bool charging = false;
    bool low() const { return level <= 3; } // time to save and warn
};
Battery battery();

// The screens' backlight: 0 off, 1 (dim) to 5 (brightest). The console uses the nearest it has
// (DSi: 1-5; DS Lite: 2-5, 1 is 2; DS: on or off) and this returns that. A DSi keeps the setting
// after it's switched off, as its own menu does. PC host: dims the window.
int setBacklight(int level);

// --- Engine-internal -----------------------------------------------------------

constexpr int NAME_MAX = 10;

// What the platform reads from the console's settings.
struct Settings
{
    char name[NAME_MAX + 1] = ""; // already ASCII (see asciiFromUtf16 / asciiFromUtf8)
    Language language = Language::English;
    uint8_t theme = 11; // 0-15; 11 is blue
    Birthday birthday;
    bool dsi = false; // running in DSi mode
};

void init(); // app::run, after platform::init: reads the settings

// Name conversion for the platforms: ASCII, Latin-1 letters without their accents;
// false (and "") if any other character appears. At most `capacity - 1` characters.
bool asciiFromUtf16(const uint16_t *text, int length, char *out, int capacity);
bool asciiFromUtf8(const char *text, char *out, int capacity);
Color themeColor(int theme); // the DS settings' 16 colours

} // namespace os
