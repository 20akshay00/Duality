// The console in the PC host (platform/os.h): the account's name, the locale, the
// computer's clock. (The lid is F3: platform.cpp.)

#include "duality/platform/pc/host_options.h"
#include "duality/platform/platform.h"

#include <SDL3/SDL.h>

#include <cstring>
#include <string>

namespace platform {

void readSettings(os::Settings &out)
{
#ifdef DL_CONSOLE_DSI
    out.dsi = true; // the game is built for the DSi: the PC host stands in for one
#endif
    // DUALITY_USER_NAME stands in for the console's owner (to try a name, or none).
    // SDL_getenv, not getenv: on Windows, getenv gives the ANSI code page, not UTF-8.
    const char *name = SDL_getenv("DUALITY_USER_NAME");
    if (!name)
        name = SDL_getenv("USERNAME"); // Windows
    if (!name)
        name = SDL_getenv("USER");
    const std::string numbered = "Player " + std::to_string(hostOptions().player);
    if (hostOptions().player > 0)
        name = numbered.c_str();
    if (name)
        os::latin1FromUtf8(name, out.name, sizeof out.name);

    int count = 0;
    if (SDL_Locale **locales = SDL_GetPreferredLocales(&count))
    {
        static constexpr const char *CODES[] = {"ja", "en", "fr", "de", "it", "es", "zh", "ko"};
        if (count > 0)
            for (int i = 0; i < int(sizeof CODES / sizeof CODES[0]); i++)
                if (std::strcmp(locales[0]->language, CODES[i]) == 0)
                    out.language = os::Language(i);
        SDL_free(locales);
    }
}

os::DateTime localTime()
{
    SDL_Time ns = 0;
    SDL_DateTime t{};
    if (!SDL_GetCurrentTime(&ns) || !SDL_TimeToDateTime(ns, &t, true))
        return {};
    return {t.year, t.month, t.day, t.hour, t.minute, t.second, t.day_of_week};
}

} // namespace platform
