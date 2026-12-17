#include "duality/platform/os.h"

#include "duality/platform/platform.h"
#include "duality/platform/dsi_launcher_param.h"
#include "duality/platform/unlaunch_autoload.h"

#include <cstdio>
#include <cstring>

namespace os {

namespace {

Settings settings_;
bool sleepOnLid_ = true;

// U+00C0..U+00FF without accents ('*' and '/' for the two signs among them).
constexpr char LATIN1[] = "AAAAAAACEEEEIIII"
                          "DNOOOOO*OUUUUYTs"
                          "aaaaaaaceeeeiiii"
                          "dnooooo/ouuuuyty";

// One code point to ASCII; 0 if there's none.
char toAscii(uint32_t c)
{
    if (c >= 32 && c < 127)
        return char(c);
    if (c >= 0xC0 && c <= 0xFF)
        return LATIN1[c - 0xC0];
    return 0;
}

bool fail(char *out)
{
    out[0] = '\0';
    return false;
}

} // namespace

DateTime now() { return platform::localTime(); }
const char *userName() { return settings_.name; }
Language language() { return settings_.language; }
Color favouriteColor() { return themeColor(settings_.theme); }
Birthday birthday() { return settings_.birthday; }
void setSleepOnLid(bool sleep) { sleepOnLid_ = sleep; }
bool sleepOnLid() { return sleepOnLid_; }
bool isDSi() { return settings_.dsi; }

Battery battery()
{
    static Battery known;
    static bool read = false;
    static uint32_t readAt = 0;
    const uint32_t now = platform::vblankCount();
    if (!read || now - readAt >= 60)
    {
        const int bits = platform::batteryLevel();
        known.level = bits & 15;
        known.charging = bits & 0x80;
        read = true;
        readAt = now;
    }
    return known;
}

int setBacklight(int level) { return platform::setBacklight(level); }

const char *startProgram(const char *path) { return platform::startProgram(path); }

const char *rebootInto(const char *path)
{
    if (std::strcmp(platform::cardRoot(), "sd:/") != 0)
        return "the file must be on the DSi's SD card";
    if (platform::readCardFile(path, 0, nullptr, 0) < 0)
        return "no such file on the SD card";
    // Unlaunch names the SD card "sdmc:/".
    char devicePath[platform::UNLAUNCH_PATH_MAX + 2];
    const int n = std::snprintf(devicePath, sizeof devicePath, "sdmc:/%s", path);
    if (n <= 0 || n > platform::UNLAUNCH_PATH_MAX)
        return "path too long for Unlaunch";
    static uint8_t block[platform::UNLAUNCH_AUTOLOAD_SIZE];
    if (!platform::unlaunchAutoload(devicePath, block))
        return "Unlaunch takes only ASCII paths";
    return platform::rebootWithAutoload(block);
}

const char *startSystemSettings(char region)
{
    uint8_t block[platform::DSI_LAUNCHER_PARAM_SIZE];
    if (!platform::systemSettingsLauncherParam(region, block))
        return "unknown region letter (J, E, P, U, C or K)";
    return platform::rebootWithLauncherParam(block);
}

const char *readWirelessOn(bool &on) { return platform::readWirelessOn(on); }

const char *setWirelessOn(bool on) { return platform::setWirelessOn(on); }

void init()
{
    settings_ = Settings{};
    platform::readSettings(settings_);
    settings_.name[OWNER_NAME_MAX] = '\0';
    sleepOnLid_ = true;
}

bool asciiFromUtf16(const uint16_t *text, int length, char *out, int capacity)
{
    int n = 0;
    for (int i = 0; i < length && text[i]; i++)
    {
        const char c = toAscii(text[i]);
        if (!c)
            return fail(out);
        if (n < capacity - 1)
            out[n++] = c;
    }
    out[n] = '\0';
    return true;
}

bool asciiFromUtf8(const char *text, char *out, int capacity)
{
    int n = 0;
    for (const unsigned char *p = reinterpret_cast<const unsigned char *>(text); *p;)
    {
        uint32_t c = *p++;
        if (c >= 0x80) // a lead byte, then 1-3 continuation bytes (10xxxxxx)
        {
            const int extra = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : -1;
            if (extra < 0)
                return fail(out);
            c &= 0x3Fu >> extra;
            for (int k = 0; k < extra; k++, p++)
            {
                if ((*p & 0xC0) != 0x80)
                    return fail(out);
                c = c << 6 | (*p & 0x3F);
            }
        }
        const char a = toAscii(c);
        if (!a)
            return fail(out);
        if (n < capacity - 1)
            out[n++] = a;
    }
    out[n] = '\0';
    return true;
}

Color themeColor(int theme)
{
    // The firmware's colours, as the DS menu shows them.
    static constexpr uint16_t COLOURS[16] = {
        0x4E0C, 0x0137, 0x0C1F, 0x7E3F, 0x025F, 0x039E, 0x03F5, 0x03E0, // grey, brown, red, pink, orange, yellow, lime, green
        0x1E80, 0x4769, 0x7AE6, 0x7960, 0x4800, 0x6811, 0x741A, 0x481F, // dark green, sea green, light blue, blue, dark blue, dark purple, purple, magenta
    };
    return Color(COLOURS[theme & 15]);
}

} // namespace os
