// KeyframeAnimation: node properties and method calls over time, written as animations/NAME.anim.json
// (or in the editor's timeline), converted into the ROM by dlscene (asset_pipeline/scenes/
// keyframe_converter.h) and played by an AnimationPlayer whose `library` names the file
// (site/internals/gameplay-helpers.md, "Keyframe animations").
//
// A track names one node by path from the player's parent ("Door/Left"; "." is the parent itself),
// the type that node must be (or derive from), and one member:
//   a property   blended from key to key along each key's curve (Trans, Ease), or, for a Step track,
//                set at each key and held; bool and enum properties always change at the key;
//   a method     without arguments, called as the time passes each key.
// The node is looked up by its path each frame, so a track finds a node added or replaced after the
// animation started, and a node freed meanwhile is never touched.
//
// Times are whole frames (60 a second); the player's time between them is fractional (speedScale).
// Before its first key a track holds the first key's value, after its last key the last one's.

#pragma once

#include "duality/core/math/scalar/easing.h"
#include "duality/nodes/object/packed_value.h"

#include <cstdint>

struct Keyframe
{
    uint16_t frame;    // from the animation's start
    Trans trans;       // the curve from this key to the next (value tracks)
    Ease ease;
    PackedValue value; // value tracks
};

enum class KeyframeTrackKind : uint8_t
{
    Value,  // blended between keys
    Step,   // each key's value from its frame on, no blending
    Method, // the method called at each key
};

struct KeyframeTrack
{
    const char *path;   // from the player's parent; "." the parent
    uint32_t typeId;    // the type the node must be or derive from
    uint32_t memberId;  // the property's or method's id (core::hashName)
    KeyframeTrackKind kind;
    PackedKind packed;  // value and step tracks: how the property packs
    const Keyframe *keys; // keyCount of them, in frame order
    int keyCount;

    // A value or step track's value at `frame` (fractions blend).
    PackedValue sample(fx12 frame) const;
};

struct KeyframeAnimation
{
    const char *name; // "intro/Open": the file's name, then the animation's
    uint32_t id;      // core::hashName(name)
    int length;       // in frames; a looping one goes round at `length`, one that doesn't ends there
    bool loop;
    const KeyframeTrack *tracks;
    int trackCount;

    // An animation by name or id; nullptr if there's none.
    static const KeyframeAnimation *find(uint32_t id);
    static const KeyframeAnimation *find(const char *name);
};

// A converted animation's entry, like AnimationEntry (render/3d/animation_data.h): the generated
// keyframes.cpp makes one per animation; the editor's previews add and remove their own.
class KeyframeAnimationEntry
{
public:
    explicit KeyframeAnimationEntry(const KeyframeAnimation &animation);
    KeyframeAnimationEntry(const KeyframeAnimationEntry &) = delete;
    KeyframeAnimationEntry &operator=(const KeyframeAnimationEntry &) = delete;
    ~KeyframeAnimationEntry();

    static KeyframeAnimationEntry *first();
    KeyframeAnimationEntry *next() const { return next_; }
    const KeyframeAnimation &animation() const { return *animation_; }

private:
    const KeyframeAnimation *animation_;
    KeyframeAnimationEntry *next_ = nullptr;
};
