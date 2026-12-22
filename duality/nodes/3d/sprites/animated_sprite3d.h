// AnimatedSprite3D (G10): a Sprite3D that plays its texture's animations, as AnimatedSprite2D does for a
// Sprite2D. Both keep where they are in a TextureAnimationPlayback (render/textures/).

#pragma once

#include "duality/nodes/3d/sprites/sprite3d.h"
#include "duality/nodes/object/signal.h"
#include "duality/render/textures/texture_animation_playback.h"
#include "duality/nodes/tree/idle_frames.h"

/// A picture in the 3D world that plays its texture's animations: the tags (or top-level layers) of its
/// art file.
///
/// Each frame is shown as long as the art file says (in 1/60 s), times 1 / speed. A non-looping
/// animation stops on its last frame and emits `finished`. Everything else is a `Sprite3D`'s: it stands on
/// its position, turns to the camera and is hidden behind walls.
///
///     { "name": "Hero", "type": "AnimatedSprite3D", "parent": ".",
///       "props": { "texture": "characters/hero", "animation": "WalkDown" } }
///
///     hero->play("WalkLeft");   // from its first frame, unless already playing
///
/// A name the texture doesn't have stops the game with a message listing its animations. The frame
/// advances before the node's `process()`, so a script derived from it may override `process()` without
/// calling this class's.
class AnimatedSprite3D : public Sprite3D
{
    DL_NODE(AnimatedSprite3D, Sprite3D)

public:
    /// Whether the animation advances. play() and stop() set it.
    bool playing = true;
    /// At the end: start over (true), or stay on the last frame, emit `finished` and stop (false).
    bool loop = true;
    /// How fast it plays: 1 as the art file says, 2 twice as fast, 0.5 half as fast.
    /// @range 0 4 0.05
    fx12 speed = 1;
    /// Emitted when an animation that doesn't loop reaches its last frame.
    Signal<AnimatedSprite3D &> finished;

    /// The animation played, by name (a tag in the art file). Empty: the texture's first animation, or
    /// all its frames. Setting another name starts it from its first frame.
    const char *animation() const { return playback_.animation(); }
    void setAnimation(const char *name);
    /// Plays an animation by name, or resumes the current one (no name).
    ///
    /// A different name starts from its first frame; the one already playing just carries on. A
    /// non-looping animation that has finished starts over. An unknown name stops the game with a message
    /// listing the texture's animations.
    void play(const char *name = nullptr);
    /// Stops advancing, keeping the current frame shown; play() resumes from it.
    void stop() { playing = false; }

protected:
    void engineProcess() override;

private:
    TextureAnimationPlayback playback_;
    CountedFrames counted_; // frames of play since the last run frame (idle frames)
};
