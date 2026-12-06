// The sound example (course chapter 9): effects, chip sounds and two kinds of music sharing the 16
// sound channels. A song of 8 channels plays; the game has chip sounds, so 4 channels are locked
// for them and Maxmod has 12, leaving 4 for effects while the song plays. A burst of 10 effects
// started by audio::play is more than that: from the fifth on, each takes the lowest-numbered
// effect's channel (Maxmod's rule), cutting it short. The Steady player's effect is never cut.
//
// Written with debug text, which is for development; a game's text is Labels.

#pragma once

#include "duality/audio/audio.h"
#include "duality/core/debug.h"
#include "duality/core/input/input.h"
#include "duality/core/math/scalar/fixed.h"
#include "duality/nodes/audio/audio_stream_player.h"
#include "duality/nodes/object/node.h"
#include "duality/nodes/object/node_ref.h"

/// Plays sounds on the buttons and prints what each one shows.
class SoundLab : public Node
{
    DL_NODE(SoundLab, Node)

public:
    /// The music player: a module at the start, Select swaps it for a streamed recording.
    NodeRef<AudioStreamPlayer> music;
    /// An effect the game controls (R): never cut short when the channels run out.
    NodeRef<AudioStreamPlayer> steady;

    void process() override
    {
        if (input::pressed("catch"))
            audio::play("fruit/catch");
        if (input::pressed("chip"))
            audio::play("ui/select");
        if (input::pressed("noise"))
            audio::play("ui/hit");
        if (input::pressed("steady"))
            steady->play();
        if (input::pressed("burst"))
            burstLeft_ = 10;
        if (input::pressed("music"))
            swapMusic();

        // The burst: one effect every 3 frames, each a little higher. Each lasts about 30 frames,
        // so up to 10 would overlap; with 4 channels free, the later ones cut effects short.
        if (burstLeft_ > 0 && --burstWait_ <= 0)
        {
            const int n = 10 - burstLeft_;
            audio::play("fruit/miss", 1, 1 + fx12::fromRaw(n * 410)); // +0.1 a step
            burstLeft_--;
            burstWait_ = 3;
        }

        print();
    }

private:
    int burstLeft_ = 0;
    int burstWait_ = 0;
    bool streamed_ = false;

    void swapMusic()
    {
        streamed_ = !streamed_;
        music->setStream(audio::find(streamed_ ? "music/hub" : "music/dark"));
        music->play(); // fades in over the player's 30 frames
    }

    void print()
    {
        const int level = (input::micLevel() * 100).toInt();

        debug::printAt(0, 0, "Sound");
        debug::printAt(2, 0, "Music  %s", streamed_ ? "hub, a recording, streamed" : "dark, a module of 8 channels");
        debug::printAt(3, 0, "       %s", streamed_ ? "810 KB in the ROM's files   " : "7 KB in RAM                 ");
        debug::printAt(4, 0, "Mic    %3d%%", level);

        // 32 columns a row.
        if (streamed_)
        {
            debug::printAt(6, 0, "The stream plays on channels  ");
            debug::printAt(7, 0, "Maxmod keeps for it; 4 are    ");
            debug::printAt(8, 0, "locked for chip sounds.       ");
        }
        else
        {
            debug::printAt(6, 0, "16 channels: up to 8 for the  ");
            debug::printAt(7, 0, "song, 4 locked for chip sounds,");
            debug::printAt(8, 0, "4 left for effects.           ");
        }

        debug::printAt(11, 0, "A      an effect (audio::play)");
        debug::printAt(12, 0, "B      a chip sound, square");
        debug::printAt(13, 0, "X      a chip sound, noise");
        debug::printAt(14, 0, "Y      a burst of 10 effects");
        debug::printAt(15, 0, "R      an AudioStreamPlayer's");
        debug::printAt(16, 0, "       effect (never cut)");
        debug::printAt(17, 0, "Select module / streamed music");
        debug::printAt(19, 0, "Blow on the microphone to see");
        debug::printAt(20, 0, "its level.");
    }
};
