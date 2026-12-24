// PondWalk (scenes/pond.scene.json, the bottom screen; not in the hub: `run pc pond`, `build
// START_SCENE=pond START_SCENE_OTHER=title`): sounds from places in the world. A frog (a chip sound) and a bell (a recording)
// repeat where they are, each an AudioStreamPlayer2D; the camera follows the wanderer, so walking pans
// and fades them. A sends a gust from the left speaker to the right (an AudioStreamPlayer's `pan`,
// tweened). Up and Down change the effects' volume.

#pragma once

#include "look.h"

#include "duality/audio/audio.h"
#include "duality/core/input/input.h"
#include "duality/nodes/2d/canvas/sprite2d.h"
#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/audio/audio_stream_player.h"
#include "duality/nodes/audio/audio_stream_player2d.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/nodes/tree/tween.h"

#include <algorithm>

/// The pond: walks the wanderer, repeats the frog and the bell, and sends the gust.
class PondWalk : public Node2D
{
    DL_NODE(PondWalk, Node2D)

public:
    /// Who walks; the camera is its child.
    NodeRef<Sprite2D> wanderer;
    /// The frog's sound, under the frog.
    NodeRef<AudioStreamPlayer2D> frog;
    /// The bell's sound, under the bell.
    NodeRef<AudioStreamPlayer2D> bell;
    /// The wind's sound: panned by a tween, from no place in the world.
    NodeRef<AudioStreamPlayer> gust;
    /// The line saying where the sounds are.
    NodeRef<Label> report;

    /// How many times the bell has rung (for replays).
    int rings = 0;
    /// The effects' volume, in tenths (Up and Down).
    /// @range 0 10
    int effectsTenths = 10;

    void ready() override
    {
        setLook(rgb15(1, 2, 6));
        frog->finished.connect<&PondWalk::onSoundEnded>(this);
        bell->finished.connect<&PondWalk::onSoundEnded>(this);
    }

    void onExitTree() override { audio::setEffectsVolume(1); } // the rest of the showcase plays at full

    void process() override
    {
        if (input::pressed("back"))
        {
            backToHub();
            return;
        }
        const int step = int(input::held("move_right")) - int(input::held("move_left"));
        wanderer->position.x = std::clamp(wanderer->position.x + step * 2, fx12(0), fx12(640));
        if (step != 0)
            wanderer->scale.x = step;
        if (input::pressed("accelerate") && !gust->playing())
        {
            gust->pan = -1;
            gust->play();
            createTween().tweenProperty(*gust, "pan", 1_fx, 60);
        }
        const int louder = int(input::pressed("move_up")) - int(input::pressed("move_down"));
        if (louder != 0)
        {
            effectsTenths = std::clamp(effectsTenths + louder, 0, 10);
            audio::setEffectsVolume(fx12(effectsTenths) / 10);
        }
        const int x = wanderer->position.x.toInt();
        report->format("frog %d  bell %d  effects %d/10", frog->globalPosition().x.toInt() - x,
                       bell->globalPosition().x.toInt() - x, effectsTenths);
    }

private:
    void onSoundEnded(AudioStreamPlayer2D &sound)
    {
        if (&sound == bell.get())
            rings++;
        sound.play(); // again, for as long as the scene is open
    }
};
