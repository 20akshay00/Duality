// ChipSoundPanel: the Inspector's editor for a chip sound (sounds/NAME.sfx.json; docs/sound.html,
// "Chip sounds"), in the manner of sfxr: buttons that make a sound of a kind at random (pickup,
// laser, explosion ...), "Mutate" for a variation, and a slider for each number. Every change
// is written to the file at once and played, as the DS plays it (the engine's own stepping into
// an emulated channel: duality/tools/chip_sound_file.h's renderChipSound). The file is the
// truth: changed outside, it's read again.

#pragma once

#include "duality/tools/chip_sound_file.h"

#include <filesystem>
#include <string>

class AssetAudio;

class ChipSoundPanel
{
public:
    void draw(const std::string &absolutePath, AssetAudio &audio);

private:
    void load(const std::string &absolutePath);
    void changed(AssetAudio &audio); // write the file, play it
    void play(AssetAudio &audio);

    std::string path_;
    std::filesystem::file_time_type loadedTime_{};
    ChipSoundSettings settings_;
    std::string error_;          // the file couldn't be read: shown, nothing editable
    std::string playError_;
    bool playOnChange_ = true;
    uint32_t seed_ = 0;          // the dice for presets and mutations
};
