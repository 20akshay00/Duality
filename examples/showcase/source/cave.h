// Lantern (scenes/lantern.scene.json): one cave across both screens (a Dual scene, one world).
// The wanderer's lantern is an ellipse window (ScreenWindow, a child of the wanderer): inside
// it nothing is dimmed; outside, both screens are dark (the scene's ScreenEnvironment) and the murals (the
// front layer) don't show. The fireflies' light is the sprite window, where the murals do.
// Walking down the passage crosses the hinge, and the light crosses with you. Blowing into the
// microphone makes the lantern gutter (input::micLevel; the PC host: hold M), and it recovers
// when you stop. Holding A records what the microphone hears (up to two seconds, audio::startRecording);
// B plays it back, and the cave echoes it.

#pragma once

#include <cstdio>
#include <cstring>

#include "look.h"

#include "duality/audio/audio.h"
#include "duality/core/input/input.h"
#include "duality/nodes/2d/compositor/screen_window.h"
#include "duality/nodes/2d/drawn/label.h"
#include "duality/nodes/2d/drawn/sprite2d.h"
#include "duality/nodes/object/node_ref.h"

/// The cave: walks the wanderer (d-pad, or tap the bottom screen to walk there).
class Cave : public Node2D
{
    DL_NODE(Cave, Node2D)

public:
    /// The wanderer (its lantern is its child).
    NodeRef<Sprite2D> wanderer;
    /// The lantern's light (an ellipse window), which gutters when you blow.
    NodeRef<ScreenWindow> lantern;
    /// What the recording is doing.
    NodeRef<Label> voice;

    void ready() override
    {
        setLook(rgb15(1, 1, 2));
        target_ = wanderer->position;
        light_ = lantern->size;
    }

    void process() override
    {
        if (input::pressed("back"))
        {
            backToHub();
            return;
        }
        Vector2 step{0, 0};
        if (input::held("move_left"))
            step.x = -2;
        if (input::held("move_right"))
            step.x = 2;
        if (input::held("move_up"))
            step.y = -2;
        if (input::held("move_down"))
            step.y = 2;
        const input::Touch &touch = input::touch();
        if (touch.held) // the stylus: walk to that point of the bottom screen (world y 256 on)
            target_ = {touch.x, 256 + touch.y};
        if (step.x != 0 || step.y != 0)
            target_ = wanderer->position + step;
        // Towards the target, 2 pixels a frame; the gap between the screens takes as long to cross as
        // its height (it is part of the world, just not shown).
        Vector2 &p = wanderer->position;
        const Vector2 d = target_ - p;
        p.x += d.x > 2 ? 2 : d.x < -2 ? -2 : d.x;
        p.y += d.y > 2 ? 2 : d.y < -2 ? -2 : d.y;
        p.x = p.x < 8 ? fx12(8) : p.x > 248 ? fx12(248) : p.x;
        p.y = p.y < 8 ? fx12(8) : p.y > 440 ? fx12(440) : p.y;
        if (d.x != 0)
            wanderer->scale.x = d.x < 0 ? -1 : 1; // face the way it walks

        // The flame: down at once with the breath, back up slowly; at a full blow, a third of its size.
        const fx12 breath = input::micLevel();
        gutter_ = breath > gutter_ ? breath : gutter_ - fx12::fromRaw(gutter_.raw() / 16 + 1);
        if (gutter_ < 0)
            gutter_ = 0;
        const fx12 keep = fx12(1) - gutter_ * fx12::fromRaw(2730); // 1 - 2/3 x gutter
        lantern->size = {light_.x * keep, light_.y * keep};

        recordAndPlay();
    }

private:
    // A held: record (to two seconds, or until released). B: play it, and a quieter echo a fifth of
    // a second later.
    void recordAndPlay()
    {
        if (input::pressed("record"))
        {
            audio::stopEffect(echo_);
            echoIn_ = 0;
            audio::startRecording(clip_);
        }
        if (input::released("record") && audio::recording() == &clip_)
            audio::stopRecording();
        if (input::pressed("play") && !audio::recording() && clip_.length() > 0)
        {
            audio::playRecording(clip_);
            echoIn_ = 12;
        }
        if (echoIn_ > 0 && --echoIn_ == 0)
            echo_ = audio::playRecording(clip_, 0.35_fx);

        char text[40];
        const int tenths = clip_.length() * 10 / MIC_SAMPLES_PER_SECOND;
        if (audio::recording() == &clip_)
            std::snprintf(text, sizeof text, "Recording %d.%d s", tenths / 10, tenths % 10);
        else if (clip_.length() > 0)
            std::snprintf(text, sizeof text, "%d.%d s recorded. B: play it", tenths / 10, tenths % 10);
        else
            std::snprintf(text, sizeof text, "Hold A: record your voice");
        if (std::strcmp(text, shown_) != 0) // the label redraws its glyphs only on a change
        {
            std::strcpy(shown_, text);
            voice->setText(text);
        }
    }

    // Two seconds (16 KB): RAM goes to recording only in the vignette that records.
    static inline RecordingBuffer<2 * MIC_SAMPLES_PER_SECOND> clip_;
    int echo_ = 0;   // the echo's effect handle
    int echoIn_ = 0; // frames until the echo
    char shown_[40] = "";
    Vector2 target_;
    Vector2 light_; // the lantern's size, unblown
    fx12 gutter_ = 0;
};
