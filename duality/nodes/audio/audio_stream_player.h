// AudioStreamPlayer: a sound a game controls (Godot's AudioStreamPlayer;
// docs/sound.html, section 8). One-off effects don't need one: audio::play.
//
//     { "name": "music", "type": "AudioStreamPlayer",
//       "props": { "stream": "music/dark", "autoplay": true, "fade": 30 } }
//     { "name": "gameOverJingle", "type": "AudioStreamPlayer", "props": { "stream": "jingles/game_over" } }
//
//     gameOverJingle->play();
//     gameOverJingle->finished.connect<&Catcher::showScore>(this);
//
// What it plays depends on its stream:
//   an effect   on a free channel; play() again restarts it (one at a time per
//               node, Godot's default); not cut short for other sounds.
//   music       through the one music player (audio::playMusic): fading in over
//               `fade` frames when it starts and out when it stops. A new scene
//               whose player asks for the song that the old scene's player is
//               fading out turns the fade around: music carries across scenes.
//   jingle      with `jingle` set (a module of at most 4 channels): on Maxmod's
//               second player, over the music, which is lowered meanwhile.
//
//   volume, pitch  fx12, 1 = as recorded (pitch: effects only)
//   loop           music only: start over at the end (true) or end
//   autoplay       play() when the node enters the tree
//   finished       emitted when the sound ends by itself (not on stop())
//
// Leaving the tree stops its sound (music fading out over `fade`).

#pragma once

#include "duality/audio/audio.h"
#include "duality/nodes/object/node.h"
#include "duality/nodes/object/signal.h"

class AudioStreamPlayer : public Node
{
    DL_NODE(AudioStreamPlayer, Node)

public:
    fx12 volume = 1;
    fx12 pitch = 1;
    bool autoplay = false;
    bool loop = true;
    bool jingle = false;
    int fade = 0; // frames
    Signal<AudioStreamPlayer &> finished;

    const SoundEntry *stream() const { return stream_; }
    void setStream(const SoundEntry *stream); // stops what this node plays

    void play();
    void stop();
    bool playing() const { return playing_; }

protected:
    void engineEnterTree() override;
    void engineExitTree() override { stop(); }
    void engineProcess() override; // notices the end of its sound

private:
    enum class Kind : uint8_t
    {
        Effect,
        Music,
        Jingle,
    };
    Kind kind() const;

    const SoundEntry *stream_ = nullptr;
    bool playing_ = false;
    int handle_ = 0;        // an effect's
    uint32_t endsAt_ = 0;   // an effect's end: audio::frame() then
};
