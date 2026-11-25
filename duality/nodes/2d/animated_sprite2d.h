// AnimatedSprite2D: a Sprite2D that plays its texture's animations (docs/art.html,
// section 6; Godot's AnimatedSprite2D).
//
//     { "name": "robot", "type": "AnimatedSprite2D",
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

#include "duality/nodes/object/signal.h"
#include "duality/nodes/2d/sprite2d.h"

class AnimatedSprite2D : public Sprite2D
{
    DL_NODE(AnimatedSprite2D, Sprite2D)

public:
    bool playing = true;
    bool loop = true;
    fx12 speed = 1;
    Signal<AnimatedSprite2D &> finished;

    const char *animation() const { return animation_; }
    void setAnimation(const char *name); // a different name restarts from its first frame
    void play(const char *name = nullptr);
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
