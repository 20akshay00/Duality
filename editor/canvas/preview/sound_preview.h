// SoundPreview: plays the sound of a selected AudioStreamPlayer (2D and 3D too) from the Inspector's Play
// button, at the node's volume, pitch and pan. The preview tree itself is silent (editor mode). It
// shares the app's AssetAudio, so one sound plays at a time in the whole editor.

#pragma once

#include "editor/canvas/preview/asset_audio.h"

#include <string>

class SoundPreview
{
public:
    explicit SoundPreview(AssetAudio &audio) : audio_(audio) {}

    // `soundsFolder`: the game's sounds/. `name`: the node's `stream`.
    void play(const std::string &soundsFolder, const std::string &name, const AssetAudio::Levels &levels);
    void stop() { audio_.stop(); }
    bool playing() const { return audio_.playing(); }
    // Why `name` didn't play the last time it was asked for ("" if it did).
    std::string problem(const std::string &name) const { return name == name_ ? problem_ : ""; }

private:
    AssetAudio &audio_;
    std::string name_, problem_;
};
