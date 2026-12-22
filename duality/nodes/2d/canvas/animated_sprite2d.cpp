#include "duality/nodes/2d/canvas/animated_sprite2d.h"

DL_TYPE(AnimatedSprite2D,
        DL_ACCESSOR(animation, animation, setAnimation),
        DL_FIELD(playing),
        DL_FIELD(loop),
        DL_FIELD(speed),
        DL_SIGNAL(finished));

void AnimatedSprite2D::setAnimation(const char *name)
{
    playback_.setAnimation(name);
}

void AnimatedSprite2D::play(const char *name)
{
    if (name)
        setAnimation(name);
    playback_.rewindIfFinished(playing, loop); // a finished one-shot animation plays again from the start
    playing = true;
}

// The frame advances before the node's process(), so a script derived from it may override process().
void AnimatedSprite2D::engineProcess()
{
    const Texture *t = texture();
    if (!t)
        return;
    bool ended = false;
    const bool running = playing && speed > 0;
    frame = playback_.advance(*t, playing, loop, speed, counted_.advance(running), ended, name());
    if (ended)
    {
        playing = false; // stays on the last frame
        finished.emit(*this);
    }
    else if (running)
        idle_frames::requestFrameIn(playback_.framesToNextFrame(*t, speed)); // the next picture's frame
}
