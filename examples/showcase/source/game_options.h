// The player's options: volumes, text speed and language, in a save slot of their own ("settings"), so
// erasing a game leaves them. The options menu (source/options_menu.h) changes them, and a scene holding
// one, shown or hidden, loads them as it starts. A game that starts elsewhere calls loadGameOptions()
// itself.
//
// The volumes and the language apply by themselves. The text speed is for the game's text to read:
//
//     line->revealSpeed = gameOptions.revealSpeed(); // a RichTextLabel, before its setText()

#pragma once

#include "duality/audio/audio.h"
#include "duality/save/save.h"
#include "duality/translation/string_table.h"

#include <algorithm>
#include <iterator>

struct GameOptions
{
    static constexpr int LOUDEST = 10;
    static constexpr const char *SLOT = "settings";
    // Characters per second at each text speed: slow, normal, fast.
    static constexpr int REVEAL_SPEEDS[] = {20, 40, 80};

    int musicVolume = LOUDEST;   // 0 to LOUDEST
    int effectsVolume = LOUDEST; // 0 to LOUDEST
    int textSpeed = 1;           // which of REVEAL_SPEEDS
    char language[8] = "";       // a column of strings.csv; "" until the player picks one: the console's

    int revealSpeed() const { return REVEAL_SPEEDS[std::clamp(textSpeed, 0, int(std::size(REVEAL_SPEEDS)) - 1)]; }

    void applyVolumes() const
    {
        audio::setMusicVolume(fx12(musicVolume) / LOUDEST);
        audio::setEffectsVolume(fx12(effectsVolume) / LOUDEST);
    }
};
DL_SAVE(GameOptions, musicVolume, effectsVolume, textSpeed, language)

inline GameOptions gameOptions; // a global: it outlives every scene

// Loads and applies the options, the first time it is called. It reads the card.
inline void loadGameOptions()
{
    static bool loaded = false;
    if (loaded)
        return;
    loaded = true;
    save::load(gameOptions, GameOptions::SLOT); // without a save the defaults stay
    gameOptions.musicVolume = std::clamp(gameOptions.musicVolume, 0, GameOptions::LOUDEST);
    gameOptions.effectsVolume = std::clamp(gameOptions.effectsVolume, 0, GameOptions::LOUDEST);
    gameOptions.applyVolumes();
    if (gameOptions.language[0])
        translation::setLanguage(gameOptions.language); // refused if a later version dropped it
}
