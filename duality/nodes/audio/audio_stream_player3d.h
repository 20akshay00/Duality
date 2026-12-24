// AudioStreamPlayer3D: an effect heard from a place in the 3D world (Godot's node of that name), by the
// current Camera3D: quieter with its distance from the camera, panned along the camera's right axis.

#pragma once

#include "duality/audio/effect_playback.h"
#include "duality/nodes/3d/node3d.h"
#include "duality/nodes/object/signal.h"

/// An effect that sounds from the node's place in the 3D world, as heard from the current `Camera3D`: to
/// the left or right of the view, and quieter with distance.
///
/// Put it under what makes the sound (a torch, a monster) and call `play()`. The volume falls evenly from
/// `volume` at the camera to silence `maxDistance` metres away. The pan is the sound's direction across
/// the view: a source straight ahead or behind sounds from both speakers, one straight to the right from
/// the right speaker. Both follow the node and the camera while the sound plays:
///
///     { "name": "Growl", "type": "AudioStreamPlayer3D", "parent": "Bramble",
///       "props": { "stream": "bramble/growl", "maxDistance": 12 } }
///
/// Without a `Camera3D` nothing hears it, and it plays silently. Hiding the node doesn't silence it.
///
/// It plays effects (a recording in RAM or a chip sound). Music has no place in the world: use an
/// `AudioStreamPlayer`. For a sound that repeats, connect `finished` to `play()`'s caller. An effect that
/// starts out of range keeps its hardware channel, one of 16, until it ends.
class AudioStreamPlayer3D : public Node3D
{
    DL_NODE(AudioStreamPlayer3D, Node3D)

public:
    /// How loud next to the camera: 1 as recorded, 0.5 half, 0 silent.
    /// @range 0 2 0.05
    fx12 volume = 1;
    /// How fast it plays: 1 as recorded, 2 an octave up. It counts when the sound starts.
    /// @range 0.25 4 0.05
    fx12 pitch = 1;
    /// How far from the camera it can be heard, in metres. The volume falls evenly to silence there.
    /// @range 1 200
    fx12 maxDistance = 20;
    /// Play when the node enters the tree.
    bool autoplay = false;
    /// Emitted when the sound ends by itself (not on stop()).
    Signal<AudioStreamPlayer3D &> finished;

    /// What it plays, by name: an effect's file under sounds/ without the extension ("bramble/growl"), a
    /// recording or a chip sound. Setting it stops what this node plays.
    const SoundEntry *stream() const { return stream_; }
    void setStream(const SoundEntry *stream);

    /// Starts the sound from the beginning (one playing already restarts).
    void play();
    /// Stops the sound; `finished` isn't emitted.
    void stop();
    /// Whether its sound is playing: from play() until it ends by itself or stop(), also while out of
    /// range.
    bool playing() const { return playing_; }

protected:
    void engineEnterTree() override;
    void engineExitTree() override;
    void engineProcess() override; // follows the node; notices the end of its sound

private:
    struct Levels
    {
        fx12 volume, pan;
    };
    // From the node's and the camera's places at the end of the last frame.
    Levels levels() const;
    void start();

    const SoundEntry *stream_ = nullptr;
    bool playing_ = false;
    bool waiting_ = false; // to start, in the frame after it entered the tree (autoplay)
    EffectPlayback effect_;
};
