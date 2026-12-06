// AnimatedSprite2D: a Sprite2D that plays its texture's animations (docs/learning/art.html,
// section 6; Godot's AnimatedSprite2D).
//
//     { "name": "Robot", "type": "AnimatedSprite2D",
//       "props": { "texture": "characters/robot_anim", "animation": "Walk" } }
//
//     robot->play("Jump");     // from its first frame (if it isn't already playing)
//     robot->stop();           // stays on the current frame
//     robot->finished.connect<&Game::onLanded>(this);  // a non-looping animation ended
//
// A texture's animations come from the art file: its tags, or its top-level
// layers, or all its frames as one ("default"). Each frame is shown for as many
// frames (at 60 per second) as the file says; `speed` scales that.
//
//   animation  the name; "" (the default) plays the texture's first animation, or
//              all its frames if it has none. An unknown name stops with a message.
//   playing    advancing (true by default); stop() / play() set it.
//   loop       true: start over at the end. false: stay on the last frame, emit
//              `finished`, and stop playing.
//   speed      1 = as the file says, 2 = twice as fast, 0.5 = half (fixed point).
//
// The frame advances in engineProcess, before the node's process(), so a
// subclass may override process() without calling this class's.

#pragma once

#include "duality/nodes/2d/canvas/sprite2d.h"
#include "duality/nodes/object/signal.h"

/// A sprite that plays its texture's animations: the tags (or top-level layers) of its art file.
///
/// Each frame is shown as long as the art file says (in 1/60 s), times 1 / speed. A non-looping
/// animation stops on its last frame and emits `finished`.
///
/// Choose it over a `Sprite2D` whose `frame` you set by hand when the art file already says which frames
/// form an animation and how long each is shown. The animations come from the file: one per tag; without
/// tags, one per top-level layer; or, with a single layer, one over all frames. Durations are rounded to
/// whole frames at 60 per second.
///
/// Set `animation` in the scene file; in code, switch with `play()` and react to the end of a non-looping
/// one through `finished`:
///
///     robot->play("Jump");                               // from its first frame, unless already playing
///     robot->finished.connect<&Player::onLanded>(this);  // in ready(): Player::onLanded(AnimatedSprite2D &)
///
/// A name the texture doesn't have stops the game with a message listing its animations. The frame
/// advances before the node's `process()`, so a script derived from it may override `process()` without
/// calling this class's.
///
/// The costs are a `Sprite2D`'s. All of the texture's frames are in video memory together, so a long
/// animation takes more of it, but stepping from frame to frame copies nothing.
class AnimatedSprite2D : public Sprite2D
{
    DL_NODE(AnimatedSprite2D, Sprite2D)

public:
    /// Whether the animation advances. play() and stop() set it.
    bool playing = true;
    /// At the end: start over (true), or stay on the last frame, emit `finished` and stop (false).
    bool loop = true;
    /// How fast it plays: 1 as the art file says, 2 twice as fast, 0.5 half as fast.
    /// @range 0 4 0.05
    fx12 speed = 1;
    /// Emitted when an animation that doesn't loop reaches its last frame.
    Signal<AnimatedSprite2D &> finished;

    /// The animation played, by name (a tag in the art file). Empty: the texture's first animation, or
    /// all its frames. Setting another name starts it from its first frame.
    const char *animation() const { return animation_; }
    void setAnimation(const char *name); // a different name restarts from its first frame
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
    void resolve();          // the animation's frames on the current texture
    void use(const TextureAnimation &a);
    int sequenceLength() const;
    int frameAt(int step) const;

    const char *animation_ = "";
    const Texture *resolvedFor_ = nullptr; // the texture `first_`... were found on
    int first_ = 0, count_ = 1;
    AnimationDirection direction_ = AnimationDirection::Forward;
    int step_ = 0;     // position in the play order (0 .. sequenceLength() - 1)
    fx12 elapsed_ = 0; // frames spent on the current one
};
