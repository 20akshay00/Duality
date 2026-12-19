// The console on the DS / DSi (platform/os.h): firmware settings, the clock, sleep.

#include "duality/platform/platform.h"

#include <nds.h>

#include <ctime>

namespace platform {

void readSettings(os::Settings &out)
{
    out.dsi = isDSiMode();
    // The ARM7 copies the firmware's user settings to PersonalData a frame or two
    // after start-up (libnds's readUserSettings). Until then it may be all zeros:
    // the version byte (5 or 6) says when it has arrived.
    for (int frames = 0; PersonalData->RESERVED0[0] == 0 && frames < 10; frames++)
        swiWaitForVBlank();
    if (PersonalData->RESERVED0[0] == 0)
        return; // no settings (an emulator without firmware): the defaults stay

    uint16_t name[os::OWNER_NAME_MAX];
    const int length = PersonalData->nameLen < os::OWNER_NAME_MAX ? PersonalData->nameLen : os::OWNER_NAME_MAX;
    for (int i = 0; i < length; i++)
        name[i] = uint16_t(PersonalData->name[i]);
    os::latin1FromUtf16(name, length, out.name, sizeof out.name);

    const int language = PersonalData->language;
    out.language = language <= int(os::Language::Chinese) ? os::Language(language) : os::Language::English;
    out.theme = PersonalData->theme & 15;
    if (PersonalData->birthMonth >= 1 && PersonalData->birthMonth <= 12 && PersonalData->birthDay >= 1)
        out.birthday = {PersonalData->birthMonth, PersonalData->birthDay};
}

os::DateTime localTime()
{
    // time() is the real-time clock, kept by the ARM7 (seconds since 1970). The
    // DS has no time zone: it is the owner's local time, so gmtime, not localtime.
    const time_t now = time(nullptr);
    tm t;
    gmtime_r(&now, &t);
    return {t.tm_year + 1900, t.tm_mon + 1, t.tm_mday, t.tm_hour, t.tm_min, t.tm_sec, t.tm_wday};
}

void sleepUntilLidOpens()
{
    // platform::init turned off libnds's own lid sleep (disableSleep: the ARM7 would
    // otherwise sleep a few frames after the lid closes, whatever the ARM9 is doing).
    // systemSleep asks the ARM7 to sleep now. Until it wakes, the lid reads closed;
    // wait here, a frame at a time, until it reads open.
    systemSleep();
    do
    {
        swiWaitForVBlank();
        scanKeys();
    } while (keysHeld() & KEY_LID);
}

int batteryLevel() { return int(getBatteryLevel()); }

int setBacklight(int level) { return int(systemSetBacklightLevel(u32(level < 0 ? 0 : level > 5 ? 5 : level))); }

} // namespace platform
