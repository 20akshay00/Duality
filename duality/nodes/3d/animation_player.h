// AnimationPlayer: plays a model's animations on its Skeleton3D (docs/learning/3d.html, section 5m; Godot's
// AnimationPlayer, the part an imported model needs).
//
//     { "name": "AnimationPlayer", "type": "AnimationPlayer",
//       "props": { "skeleton": "../Skeleton3D", "library": "walker", "autoplay": "Walk" } }
//
//     player->play("Run", 0.2);                                 // crossfade over a fifth of a second
//     player->animationFinished.connect<&Hero::onLanded>(this);  // one that doesn't loop ended
//
// Time advances in engineProcess, 1/60 s a frame times speedScale, and the skeleton is told which
// frame to show (Skeleton3D::showAnimation, or showBlend while crossfading); the bones are worked
// out when the meshes are drawn.
//
// A crossfade keeps the old animation advancing and moves the weight from it to the new one in a
// straight line, over the blend time (counted in the new animation's samples, so speedScale speeds
// it up too). A play() during a crossfade fades from whichever of the two weighs more at that moment.

#pragma once

#include "duality/nodes/3d/skeleton3d.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/nodes/object/signal.h"

/// Plays an imported model's animations: walk cycles, jumps, waves.
///
/// A model with animations imports with an `AnimationPlayer` beside its `Skeleton3D`. Name the animation
/// to start in `autoplay`, or switch from a script with `play()`. Each animation loops unless its import
/// settings say otherwise; one that doesn't loop holds its last pose and emits `animationFinished`.
///
///     player->play("Run");                                     // from its start, unless already playing
///     player->play("Idle", 0.25);                              // blend into it over a quarter second
///     player->animationFinished.connect<&Hero::onLanded>(this); // in ready(): Hero::onLanded(AnimationPlayer &)
///
/// The animation names are the ones in Blender (its actions). An unknown name stops the game with a
/// message listing the model's animations.
///
/// Playing costs the CPU a little per bone for every skinned mesh drawn, each frame (twice that while
/// blending two animations); the animation's samples are in the ROM (by default 15 a second, blended in
/// between).
class AnimationPlayer : public Node
{
    DL_NODE(AnimationPlayer, Node)

public:
    /// The skeleton it poses: a `Skeleton3D`, by path from this node ("../Skeleton3D").
    NodeRef<Skeleton3D> skeleton;
    /// Whose animations: a model's name ("walker" for models/walker.glb). The model's converter sets it.
    const char *library = "";
    /// The animation started when the scene starts (its name in Blender). Empty: none, the model rests.
    /// @animation
    const char *autoplay = "";
    /// How fast it plays: 1 as made, 2 twice as fast, 0.5 half as fast.
    /// @range 0 4 0.05
    fx12 speedScale = 1;
    /// How long `play()` blends from one animation into the next, in seconds, when it isn't given a
    /// time. 0: switches at once.
    /// @range 0 2 0.05
    fx12 defaultBlendTime = 0;
    /// Emitted when an animation starts from its beginning: by `play()` (also `autoplay`), not when a
    /// paused one resumes or a looping one goes round.
    Signal<AnimationPlayer &> animationStarted;
    /// Emitted when an animation that doesn't loop reaches its end.
    Signal<AnimationPlayer &> animationFinished;

    /// Plays an animation by name, or resumes the paused one (no name).
    ///
    /// A different name starts from its beginning, blended in from the pose before over `blendTime`
    /// seconds (left out: `defaultBlendTime`; 0: at once); the one already playing carries on. A
    /// finished one starts over. An unknown name stops the game with a message listing the model's
    /// animations.
    void play(const char *name = nullptr, fx12 blendTime = -1);
    /// Stops where it is, holding the pose; play() resumes from there.
    void pause() { playing_ = false; }
    /// Stops and goes back to the start: the next play() begins the animation again. The pose stays
    /// until then.
    void stop();
    /// Moves the animation on by `seconds` (times `speedScale`), as each frame does while it plays.
    /// Works paused too: step a paused animation by hand, or jump ahead.
    void advance(fx12 seconds);
    /// Whether an animation is advancing.
    bool isPlaying() const { return playing_; }
    /// The animation playing or paused, by name ("" if none).
    const char *currentAnimation() const;
    /// Where it is in the animation, in seconds.
    fx12 currentAnimationPosition() const;
    /// How long the animation playing or paused lasts, in seconds (0 if none).
    fx12 currentAnimationLength() const;

protected:
    void engineProcess() override;

private:
    const AnimationData &find(const char *name) const;
    void advanceFrames(fx12 frames); // in animation_'s samples
    void show();

    const AnimationData *animation_ = nullptr;
    fx12 frame_ = 0; // in the animation's samples
    bool playing_ = false;
    bool autoplayDone_ = false;
    bool stopped_ = false; // by stop(): the next play() starts from the beginning
    // A crossfade: from fadeFrom_ (nullptr: the rest pose) at fadeFromFrame_ (in its samples), done
    // fadeDone_ of fadeLength_ (in animation_'s samples).
    bool fading_ = false;
    const AnimationData *fadeFrom_ = nullptr;
    fx12 fadeFromFrame_ = 0;
    fx12 fadeDone_ = 0;
    fx12 fadeLength_ = 0;
};
