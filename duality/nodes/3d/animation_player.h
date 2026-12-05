// AnimationPlayer: plays a model's animations on its Skeleton3D (docs/3d.html, section 5m; Godot's
// AnimationPlayer, the part an imported model needs).
//
//     { "name": "AnimationPlayer", "type": "AnimationPlayer",
//       "props": { "skeleton": "../Skeleton3D", "library": "walker", "autoplay": "Walk" } }
//
//     player->play("Run");
//     player->animationFinished.connect<&Hero::onLanded>(this);  // one that doesn't loop ended
//
// Time advances in engineProcess, 1/60 s a frame times speedScale, and the skeleton is told which
// frame to show (Skeleton3D::showAnimation); the bones are worked out when the meshes are drawn.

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
///     player->animationFinished.connect<&Hero::onLanded>(this); // in ready(): Hero::onLanded(AnimationPlayer &)
///
/// The animation names are the ones in Blender (its actions). An unknown name stops the game with a
/// message listing the model's animations.
///
/// Playing costs the CPU a little per bone for every skinned mesh drawn, each frame; the animation's
/// samples are in the ROM (by default 15 a second, blended in between).
class AnimationPlayer : public Node
{
    DL_NODE(AnimationPlayer, Node)

public:
    /// The skeleton it poses: a `Skeleton3D`, by path from this node ("../Skeleton3D").
    NodeRef<Skeleton3D> skeleton;
    /// Whose animations: a model's name ("walker" for models/walker.glb). The model's converter sets it.
    const char *library = "";
    /// The animation started when the scene starts (its name in Blender). Empty: none, the model rests.
    const char *autoplay = "";
    /// How fast it plays: 1 as made, 2 twice as fast, 0.5 half as fast.
    /// @range 0 4 0.05
    fx12 speedScale = 1;
    /// Emitted when an animation that doesn't loop reaches its end.
    Signal<AnimationPlayer &> animationFinished;

    /// Plays an animation by name, or resumes the paused one (no name).
    ///
    /// A different name starts from its beginning; the one already playing carries on. A finished one
    /// starts over. An unknown name stops the game with a message listing the model's animations.
    void play(const char *name = nullptr);
    /// Stops where it is, holding the pose; play() resumes from there.
    void pause() { playing_ = false; }
    /// Stops and goes back to the start: the next play() begins the animation again. The pose stays
    /// until then.
    void stop();
    /// Whether an animation is advancing.
    bool isPlaying() const { return playing_; }
    /// The animation playing or paused, by name ("" if none).
    const char *currentAnimation() const;
    /// Where it is in the animation, in seconds.
    fx12 currentAnimationPosition() const;

protected:
    void engineProcess() override;

private:
    const AnimationData &find(const char *name) const;

    const AnimationData *animation_ = nullptr;
    fx12 frame_ = 0; // in the animation's samples
    bool playing_ = false;
    bool autoplayDone_ = false;
};
