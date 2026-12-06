// AudioStreamPlayer: a sound a game controls (Godot's AudioStreamPlayer;
// docs/learning/sound.html, section 8). One-off effects don't need one: audio::play.
//
//     { "name": "Music", "type": "AudioStreamPlayer",
//       "props": { "stream": "music/dark", "autoplay": true, "fade": 30 } }
//     { "name": "GameOverJingle", "type": "AudioStreamPlayer", "props": { "stream": "jingles/game_over" } }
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

/// A sound the game controls: music, a jingle, or an effect to start and stop. (One-off effects need no
/// node: audio::play.)
///
/// Use one for music, a loop the game stops later (an engine hum), or a jingle whose end it waits for;
/// a click or a hit is simpler as `audio::play("ui/click")`, which fires and forgets. What `stream` names decides how it plays: a recording
/// or chip sound as an effect, a module as music, or as a jingle with `jingle` set.
///
/// `autoplay` starts it when the node enters the tree; otherwise the game calls `play()`, which restarts
/// an effect that is already playing. `finished` is emitted when the sound ends by itself, not on
/// `stop()`:
///
///     gameOverJingle->play();
///     gameOverJingle->finished.connect<&Catcher::showScore>(this);
///
/// Music fades in over `fade` frames and out when stopped. Leaving the tree stops the sound, but a new
/// scene whose player asks for the same song keeps it playing, so music carries across scenes. `pitch`
/// applies to effects only; `loop` and `fade` to music only.
///
/// The DS has 16 hardware sound channels, each playing one sound at a time. Music takes as many as its
/// song has and effects take free ones; a node's effect is not cut short when they run out, while an
/// `audio::play` effect may be. There is one music player, so starting another song replaces the one
/// playing: songs fade out and in but don't cross-fade. A jingle is a module of at most 4 channels,
/// played over the music, which is lowered meanwhile.
class AudioStreamPlayer : public Node
{
    DL_NODE(AudioStreamPlayer, Node)

public:
    /// How loud: 1 as recorded, 0.5 half, 0 silent.
    /// @range 0 2 0.05
    fx12 volume = 1;
    /// How fast an effect plays: 1 as recorded, 2 an octave up (effects only).
    /// @range 0.25 4 0.05
    fx12 pitch = 1;
    /// Play when the node enters the tree.
    bool autoplay = false;
    /// Music only: start over at the end (true), or end and emit `finished`.
    bool loop = true;
    /// Play a short module (at most 4 channels) over the music, which is lowered meanwhile.
    bool jingle = false;
    /// Music only: frames to fade in when it starts and out when it stops (60 is a second).
    /// @range 0 600
    int fade = 0; // frames
    /// Emitted when the sound ends by itself (not on stop()).
    Signal<AudioStreamPlayer &> finished;

    /// What it plays, by name: a file under sounds/ without the extension ("music/dark"). An effect (a
    /// recording or a chip sound), or a module (music, or a jingle with `jingle`). Setting it stops what
    /// this node plays.
    const SoundEntry *stream() const { return stream_; }
    void setStream(const SoundEntry *stream); // stops what this node plays

    /// Starts the sound from the beginning (an effect playing already restarts).
    void play();
    /// Stops the sound (music fades out over `fade`); `finished` isn't emitted.
    void stop();
    /// Whether its sound is playing: from play() until it ends by itself or stop().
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
