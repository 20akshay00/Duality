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
// fadeOut() is a crossfade into nothing: animation_ is nullptr and fadeFrom_ keeps the time.
//
// The same player plays keyframe animations (nodes/tree/keyframe_animation.h): a `library` that names
// an animations/NAME.anim.json file. Those set node properties and call methods; they don't crossfade
// (a blend time is ignored), and need no skeleton. A name is looked up among the keyframe animations
// first, then the model's.
//
// A player with a boneMask drives the skeleton's masked layer (Skeleton3D::showMasked), where
// "nothing" is the base player's pose rather than the rest pose. Markers (AnimationData) are emitted
// as the time passes them, in order, before animationFinished; a handler may play() another one, and
// the markers still to come of the old one are then dropped.

#pragma once

#include "duality/nodes/3d/skeleton/skeleton3d.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/nodes/object/signal.h"
#include "duality/nodes/tree/keyframe_animation.h"

/// Plays animations: a model's (walk cycles, jumps, waves) or keyframed ones that move any node's
/// properties and call its methods (a door swinging open, a title sliding in, a cutscene).
///
/// A model with animations imports with an `AnimationPlayer` beside its `Skeleton3D`. Name the animation
/// to start in `autoplay`, or switch from a script with `play()`. Each animation loops unless its import
/// settings say otherwise; one that doesn't loop holds its last pose and emits `animationFinished`.
///
/// Keyframed animations live in `animations/NAME.anim.json`, made in the editor's Animation panel: set
/// `library` to NAME. Their tracks name nodes by path from this player's parent, so put the player
/// beside the nodes it moves. They play in the same way, without crossfades, and need no skeleton.
///
///     player->play("Run");                                     // from its start, unless already playing
///     player->play("Idle", 0.25);                              // blend into it over a quarter second
///     player->animationFinished.connect<&Hero::onLanded>(this); // in ready(): Hero::onLanded(AnimationPlayer &)
///
/// The animation names are the ones in Blender (its actions). An unknown name stops the game with a
/// message listing the model's animations.
///
/// To play one animation on part of the body over another (casting while walking), add a second
/// `AnimationPlayer` on the same skeleton and set its `boneMask` to the bone where that part starts
/// ("Spine"). It poses that bone and every bone below it, kept joined to what the first player
/// shows; `fadeOut()` hands the bones back.
///
///     upperBody->play("CastStart", 0.1);
///     upperBody->queue("Cast");                                 // after the wind-up ends
///     upperBody->markerReached.connect<&Hero::onMarker>(this);  // Hero::onMarker(AnimationPlayer &, const char *)
///
/// Playing costs the CPU a little per bone for every skinned mesh drawn, each frame (twice that while
/// blending two animations); the animation's samples are in the ROM (by default 15 a second, blended in
/// between). A masked player adds about as much again for the bones it poses.
class AnimationPlayer : public Node
{
    DL_NODE(AnimationPlayer, Node)

public:
    /// The skeleton it poses: a `Skeleton3D`, by path from this node ("../Skeleton3D"). Empty for a
    /// player of keyframed animations only.
    NodeRef<Skeleton3D> skeleton;
    /// Whose animations: a model's name ("walker" for models/walker.glb; the model's converter sets
    /// it), or a keyframe file's ("intro" for animations/intro.anim.json).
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
    /// Plays on part of the skeleton only, over another `AnimationPlayer` on it: the bone named here
    /// (as in Blender) and every bone below it. Empty: the whole skeleton. One player a skeleton may
    /// have a mask.
    /// @bone
    const char *boneMask = "";
    /// Emitted when an animation starts from its beginning: by `play()` (also `autoplay`), not when a
    /// paused one resumes or a looping one goes round.
    Signal<AnimationPlayer &> animationStarted;
    /// Emitted when an animation that doesn't loop reaches its end.
    Signal<AnimationPlayer &> animationFinished;
    /// Emitted when the animation passes one of its markers, with the marker's name. Markers are set
    /// in the model's import settings ("markers"), in seconds from the animation's start.
    Signal<AnimationPlayer &, const char *> markerReached;

    /// Plays an animation by name, or resumes the paused one (no name).
    ///
    /// A different name starts from its beginning, blended in from the pose before over `blendTime`
    /// seconds (left out: `defaultBlendTime`; 0: at once); the one already playing carries on. A
    /// finished one starts over. An unknown name stops the game with a message listing the model's
    /// animations.
    void play(const char *name = nullptr, fx12 blendTime = -1);
    /// Plays an animation after the current one: when one that doesn't loop ends, or one that loops
    /// comes round, blended over `defaultBlendTime`. Holds one: a second queue() replaces it, and
    /// play(), stop() and fadeOut() forget it. With nothing playing it plays at once.
    void queue(const char *name);
    /// Blends out of the animation over `blendTime` seconds (left out: `defaultBlendTime`; 0: at
    /// once), then stops with none: with a `boneMask` the bones go back to the player below, without
    /// one the model goes to its rest pose.
    void fadeOut(fx12 blendTime = -1);
    /// Stops where it is, holding the pose; play() resumes from there.
    void pause() { playing_ = false; }
    /// Stops and goes back to the start: the next play() begins the animation again. The pose stays
    /// until then.
    void stop();
    /// Moves the animation on by `seconds` (times `speedScale`), as each frame does while it plays.
    /// Works paused too: step a paused animation by hand, or jump ahead.
    void advance(fx12 seconds);
    /// Whether an animation is advancing (not while fading out).
    bool isPlaying() const { return playing_; }
    /// The animation playing or paused, by name ("" if none).
    const char *currentAnimation() const;
    /// Where it is in the animation, in seconds.
    fx12 currentAnimationPosition() const;
    /// How long the animation playing or paused lasts, in seconds (0 if none).
    fx12 currentAnimationLength() const;

protected:
    void engineProcess() override;
    void engineExitTree() override;

private:
    const AnimationData &find(const char *name) const;
    const KeyframeAnimation *findKeyframes(const char *name) const; // nullptr: none of that name
    // Keyframe animations: the frame's values written, and the method keys from `from` to `to` called
    // (each end only if its `with...`) while `animation` stays the one playing. A key fires on the
    // frame the time reaches it.
    void applyKeyframes();
    void callKeys(const KeyframeAnimation &animation, fx12 from, bool withFrom, fx12 to, bool withTo);
    Node &trackNode(const KeyframeTrack &track) const;
    void advanceKeyframes(fx12 frames);
    void start(const AnimationData &animation, fx12 blendTime);
    void playQueued();
    // The animation whose samples count time: animation_, or while fading out, fadeFrom_.
    const AnimationData *clock() const { return animation_ ? animation_ : fadeFrom_; }
    void advanceFrames(fx12 frames); // in clock()'s samples
    // Emits the markers of `animation` in [from, to), and at `to` too if `withEnd`, while it stays
    // the one playing.
    void emitMarkers(const AnimationData &animation, fx12 from, fx12 to, bool withEnd);
    int maskBone() const;
    void show();

    const AnimationData *animation_ = nullptr;
    // A keyframe animation playing instead (animation_ is then nullptr); frame_ counts its frames.
    const KeyframeAnimation *keyframes_ = nullptr;
    const KeyframeAnimation *queuedKeyframes_ = nullptr;
    fx12 frame_ = 0; // in the animation's samples
    bool playing_ = false;
    bool autoplayDone_ = false;
    bool stopped_ = false; // by stop(): the next play() starts from the beginning
    const AnimationData *queued_ = nullptr;
    mutable const char *resolvedMask_ = nullptr; // the `boneMask` text maskBone_ was found for
    mutable int maskBone_ = -1;
    // A crossfade: from fadeFrom_ (nullptr: the rest pose) at fadeFromFrame_ (in its samples), done
    // fadeDone_ of fadeLength_ (in animation_'s samples).
    bool fading_ = false;
    const AnimationData *fadeFrom_ = nullptr;
    fx12 fadeFromFrame_ = 0;
    fx12 fadeDone_ = 0;
    fx12 fadeLength_ = 0;
};
