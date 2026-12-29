// AudioStreamPlayer2D: an effect heard from a place in the 2D world (Godot's node of that name):
// panned by where the node shows on its screen, quieter with its distance from the screen's middle.
// The screen is the one the node is on, seen through its Camera2D (nodes/2d/on_screen/screen_place.h).

#pragma once

#include "duality/audio/effect_playback.h"
#include "duality/nodes/2d/canvas/node2d.h"
#include "duality/nodes/object/signal.h"

/// An effect that sounds from the node's place in the 2D world: to the left or right as the node is on the
/// screen, and quieter the further it is from the screen's middle.
///
/// Put it under what makes the sound (a door, a frog, a passing car) and call `play()`. The volume falls
/// evenly from `volume` at the middle of the screen to silence `maxDistance` pixels away, so a sound can
/// be heard before its source comes into view. The pan reaches a speaker fully at that edge of the screen.
/// Both follow the node, and the screen's `Camera2D`, while the sound plays:
///
///     { "name": "Croak", "type": "AudioStreamPlayer2D", "parent": "Frog",
///       "props": { "stream": "frog/croak", "maxDistance": 300 } }
///
/// With two screens showing one world, the screen that shows the node counts, or the one nearer to it. A
/// node under a `CanvasLayer` is where the layer shows it. Hiding the node doesn't silence it.
///
/// It plays effects (a recording in RAM or a chip sound). Music has no place in the world: use an
/// `AudioStreamPlayer`. For a sound that repeats, connect `finished` to `play()`'s caller. An effect that
/// starts out of range keeps its hardware channel, one of 16, until it ends.
class AudioStreamPlayer2D : public Node2D
{
    DL_NODE(AudioStreamPlayer2D, Node2D)

public:
    /// How loud at the middle of the screen: 1 as recorded, 0.5 half, 0 silent.
    /// @range 0 2 0.05
    fx12 volume = 1;
    /// How fast it plays: 1 as recorded, 2 an octave up. It counts when the sound starts.
    /// @range 0.25 4 0.05
    fx12 pitch = 1;
    /// How far from the middle of the screen it can be heard, in pixels (a screen is 256 wide). The volume
    /// falls evenly to silence there.
    /// @range 1 2048
    fx12 maxDistance = 256;
    /// Play when the node enters the tree.
    bool autoplay = false;
    /// Emitted when the sound ends by itself (not on stop()).
    Signal<AudioStreamPlayer2D &> finished;

    /// What it plays, by name: an effect's file under sounds/ without the extension ("frog/croak"), a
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
    // The camera that moves the node's screen has a view (not in the frame it entered the tree).
    bool viewKnown() const;
    void start();

    const SoundEntry *stream_ = nullptr;
    bool playing_ = false;
    bool waiting_ = false; // to start: once the camera has a view; autoplay's in the first frame
    EffectPlayback effect_;
};
