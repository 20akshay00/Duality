// L switches between strings.csv's English and French (docs/game-features-plan.md, F9). The menu and
// Talk both call it, and both may in one frame: setLanguage only asks for the change (it comes with
// the next frame), and both read the same current language, so they ask for the same one.

#pragma once

#include "duality/audio/audio.h"
#include "duality/core/input/input.h"
#include "duality/translation/string_table.h"

#include <cstring>

inline void switchLanguageOnL()
{
    if (!input::pressed("language"))
        return;
    translation::setLanguage(std::strcmp(translation::language(), "fr") == 0 ? "en" : "fr");
    audio::play("ui/move");
}
