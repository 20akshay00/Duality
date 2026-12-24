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
// The lid: on the frame it closes, every node's onLidClosed() runs (node.h); after that
// frame the console sleeps until the lid opens, and then every node's onLidOpened()
// runs. Sleep only starts between frames, so it never cuts a save in half. A game
// that keeps running with the lid shut (music) calls os::setSleepOnLid(false); it
// still gets onLidClosed() / onLidOpened(). PC host: F3 is the lid.

#pragma once

#include "duality/core/color.h"

#include <cstdint>

/// @page OS
/// The console itself: the date and time, its owner's settings, the battery, the backlight,
/// sleeping when the lid closes, and starting another program.
///
///     os::DateTime t = os::now();                   // t.hour, t.weekday, ...
///     if (!*progress.name) copy(os::userName());    // the owner's name, from the console's settings
///
/// DS / DSi: the real-time clock and the owner's settings in the console. PC host: the
/// computer's clock, the account's name and the locale. The settings are read once at
/// start-up, so these calls cost nothing.
///
/// The lid: on the frame it closes, every node's onLidClosed() runs; after that frame the
/// console sleeps until the lid opens, and then every node's onLidOpened() runs. Sleep only
/// starts between frames, so it never cuts a save in half. PC host: F3 is the lid.

namespace os {

/// A date and time of day, as the console's clock gives it.
struct DateTime
{
    /// The year, in full: 2026, say.
    int year = 2000;
    /// The month, 1-12.
    int month = 1;
    /// The day of the month, 1-31.
    int day = 1;
    /// The time of day: hour 0-23, minute 0-59, second 0-59.
    int hour = 0, minute = 0, second = 0;
    /// The day of the week: 0 = Sunday to 6 = Saturday.
    int weekday = 6; // (1 January 2000 was a Saturday)
};

/// The date and time on the console's clock, as its owner set it (no time zone).
DateTime now();

/// The language chosen in the console's settings.
enum class Language : uint8_t
{
    Japanese, English, French, German, Italian, Spanish, Chinese, Korean,
};

/// The owner's birthday, from the console's settings.
struct Birthday
{
    /// Month 1-12 and day 1-31; both 0 when unknown.
    int month = 0, day = 0;
    /// True if the owner entered a birthday.
    bool known() const { return month != 0; }
};

/// The owner's name, at most 10 characters.
///
/// Accented Latin letters are kept (the fonts have Latin-1). "" when unset or when the
/// name has other characters (a Japanese name, say): fall back to a name of the game's own.
const char *userName();
/// The language of the console's settings: Japanese, English, French, German, Italian, Spanish,
/// Chinese or Korean.
Language language();
/// The owner's favourite colour: one of the 16 theme colours of the console's settings.
Color favouriteColor();
/// The owner's birthday; check known() first.
Birthday birthday();

/// Sleep when the lid closes (true, the default), or keep running (music players).
///
/// Either way every node gets onLidClosed() when the lid closes and onLidOpened() when it opens.
void setSleepOnLid(bool sleep);
/// True if the console sleeps when the lid closes.
bool sleepOnLid();

/// True on a DSi running the game in DSi mode: the CPU at 134 MHz (twice the DS's) and 16 MB
/// of RAM.
///
/// A game whose project.json says "console": "DSi" only runs there; one for the DS (the
/// default) runs on both and only runs faster on a DSi. PC host: true when the game is built
/// for the DSi.
bool isDSi();

/// The battery's state.
struct Battery
{
    /// The charge, 0-15. A DSi measures it; a DS only knows high or low, given as 15 and 3.
    int level = 15;
    /// True while the charger is in.
    bool charging = false;
    /// True when the level is 3 or less: time to save and warn the player.
    bool low() const { return level <= 3; }
};
// Asked of the console at most once a second (a round trip to the ARM7).
/// The battery's level and whether it is charging. Cheap: call it as often as you like.
///
/// PC host: the computer's battery, or the level chosen in the resource monitor (F4).
Battery battery();

/// Sets the screens' backlight: 0 off, 1 (dim) to 5 (brightest); returns the level used.
///
/// The console uses the nearest level it has (DSi: 1-5; DS Lite: 2-5, 1 becomes 2; DS: on or
/// off). A DSi keeps the setting after it is switched off, as its own menu does. PC host: dims
/// the window.
int setBacklight(int level);

/// Starts another program, the .nds file at `path` (from the card's root, as card::read takes
/// it), and quits this one. Returns only when it can't, with the reason.
///
/// Save first: nothing runs after the call. The program gets its own path as its one argument.
/// DS / DSi: needs `START_PROGRAMS := 1` in the game's Makefile, and the game must have been
/// started by TWiLight Menu++, whose loader it reuses (it stays in RAM after a launch). That
/// loader keeps pointing at the program: if the program just quits, it starts again, unless it
/// is one of TWiLight's own, which point the loader back at the menu. PC host: prints which
/// program it would start, then quits.
const char *startProgram(const char *path);

/// Restarts the console and has Unlaunch start the .nds file at `path` (from the card's root, as
/// card::read takes it). Returns only when it can't, with the reason.
///
/// Unlike startProgram, the next program finds the hardware as after power-on, whatever this one
/// set up; main RAM is kept, so flags left there for it arrive. Use it to start a program that
/// fails after another has run (TWiLight Menu++ launching a retail game). Save first. Needs a DSi
/// with Unlaunch installed and the file on its SD card: a DS or a flashcart gets the reason back,
/// and a DSi without Unlaunch restarts into its own menu. PC host: prints which program it would
/// start, then quits.
const char *rebootInto(const char *path);

/// Restarts the console into the DSi's System Settings. Returns only when it can't, with the
/// reason. `region` is the console's region letter (J Japan, E USA, P Europe, U Australia,
/// C China, K Korea): System Settings is a different title in each, and a wrong letter starts
/// nothing. Save first. DSi: needs `DSI_SYSTEM := 1` in the game's Makefile. PC host: prints what
/// it would start, then quits.
const char *startSystemSettings(char region);

/// Reads whether the DSi's wireless hardware is on (its Wi-Fi light). nullptr on success, with
/// `on` set; else the reason, `on` untouched. DSi: needs `DSI_SYSTEM := 1`; the DS has no switch.
/// PC host: a flag that starts on.
const char *readWirelessOn(bool &on);

/// Switches the DSi's wireless hardware on or off, as its own menu's setting does: the light,
/// and the radio for the programs started after this one. nullptr on success, else the reason.
/// The DSi may not keep it through power-off, and TWiLight Menu++ sets it again at its start
/// from its own settings. DSi: needs `DSI_SYSTEM := 1`. PC host: sets the flag.
const char *setWirelessOn(bool on);

// --- Engine-internal -----------------------------------------------------------

// The owner's name in the console settings, in characters (not NAME_MAX: macOS defines that macro).
constexpr int OWNER_NAME_MAX = 10;

// What the platform reads from the console's settings.
struct Settings
{
    char name[OWNER_NAME_MAX + 1] = ""; // already Latin-1 (see latin1FromUtf16 / latin1FromUtf8)
    Language language = Language::English;
    uint8_t theme = 11; // 0-15; 11 is blue
    Birthday birthday;
    bool dsi = false; // running in DSi mode
};

void init(); // app::run, after platform::init: reads the settings

// Name conversion for the platforms: one Latin-1 byte per character, as the fonts index them
// (ASCII and accented Latin letters); false (and "") if any other character appears. At most
// `capacity - 1` characters.
bool latin1FromUtf16(const uint16_t *text, int length, char *out, int capacity);
bool latin1FromUtf8(const char *text, char *out, int capacity);
Color themeColor(int theme); // the DS settings' 16 colours

} // namespace os
