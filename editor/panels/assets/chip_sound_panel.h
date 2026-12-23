// ChipSoundPanel: the Inspector's editor for a chip sound (sounds/NAME.sfx.json; docs/learning/sound.html,
// "Chip sounds"), in the manner of sfxr: buttons that make a sound of a kind at random (pickup,
// laser, explosion ...), "Mutate" for a variation, and a slider for each number. Every change
// is written to the file at once and played, as the DS plays it (the engine's own stepping into
// an emulated channel: duality/asset_pipeline/sound/chip_sound_file.h's renderChipSound). The file is the
// truth: changed outside, it's read again.
//
// Undo / Redo (the buttons, or Ctrl+Z / Ctrl+Shift+Z / Ctrl+Y while the Inspector has the focus,
// ahead of the scene's undo): every change since the file was selected, to experiment freely.

#pragma once

#include "duality/asset_pipeline/sound/chip_sound_file.h"

#include <filesystem>
#include <string>
#include <vector>

class AssetAudio;

class ChipSoundPanel
{
public:
    void draw(const std::string &absolutePath, AssetAudio &audio);
    // The files written since the last call (AssetInspector::takeWrittenFiles).
    std::vector<std::string> takeWritten() { return std::move(written_); }

private:
    void load(const std::string &absolutePath);
    void changed(AssetAudio &audio); // write the file, play it
    void play(AssetAudio &audio);
    void write();                                    // settings_ into the file
    void step(std::vector<ChipSoundSettings> &from, std::vector<ChipSoundSettings> &to, AssetAudio &audio); // undo / redo

    std::string path_;
    std::filesystem::file_time_type loadedTime_{};
    ChipSoundSettings settings_;
    ChipSoundSettings saved_;                        // as in the file (settings_ moves while a slider drags)
    std::vector<ChipSoundSettings> undo_, redo_;     // earlier and undone states of this file
    std::string error_;          // the file couldn't be read: shown, nothing editable
    std::string playError_;
    bool playOnChange_ = true;
    uint32_t seed_ = 0;          // the dice for presets and mutations
    std::vector<std::string> written_;
};
