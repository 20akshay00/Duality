// Where a texture's animation is (docs/learning/art.html, section 6): which named run of frames plays,
// its step in the play order and the time spent on the current frame. AnimatedSprite2D and
// AnimatedSprite3D each hold one and keep their `playing`, `loop` and `speed` as their own registered
// fields, passing them in.
//
// The animation's frames are found on the texture lazily, at the next advance(), so a name set before the
// texture (a scene file's order) or a texture swapped later still finds its run.

#pragma once

#include "duality/core/math/scalar/fixed.h"
#include "duality/render/textures/texture.h"

class TextureAnimationPlayback
{
public:
    // "" (the default): the texture's first animation, or all its frames.
    const char *animation() const { return animation_; }
    // Another name starts it from its first frame (found at the next advance()).
    void setAnimation(const char *name);
    // A non-looping animation that stopped on its last frame goes back to its first (play() after it
    // finished).
    void rewindIfFinished(bool playing, bool loop);

    // `frames` frames of time (each `speed` frames' worth while `playing`; more than 1 after idle frames,
    // 0 to only find the animation) on `texture`, which must not be null. Returns the frame to show.
    // `finished` is set when a non-looping animation reached its last frame now: the owner turns
    // `playing` off and emits its signal. An unknown name panics, naming `owner`.
    int advance(const Texture &texture, bool playing, bool loop, fx12 speed, int frames, bool &finished,
                const char *owner);
    // Frames until the shown frame changes at `speed` (above 0), at least 1: the frame the owner asks to
    // wake at (nodes/tree/idle_frames.h). After advance() on the same texture.
    int framesToNextFrame(const Texture &texture, fx12 speed) const;

private:
    void resolve(const Texture &texture, const char *owner);
    void use(const TextureAnimation &a);
    int sequenceLength() const;
    int frameAt(int step) const;

    const char *animation_ = "";
    const Texture *resolvedFor_ = nullptr; // the texture first_... were found on
    int first_ = 0, count_ = 1;
    AnimationDirection direction_ = AnimationDirection::Forward;
    int step_ = 0;     // position in the play order (0 .. sequenceLength() - 1)
    fx12 elapsed_ = 0; // frames spent on the current one
};
