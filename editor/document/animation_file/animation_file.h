// AnimationFile: one animations/NAME.anim.json open in the Animation panel (keyframe_converter.h has
// the format; site/internals/gameplay-helpers.md, "Keyframe animations"), its edits and their undo.
//
// The file's JSON is the data: values stay in scene files' notation, as the Inspector writes them, and
// the converter (through RuntimeKeyframes) checks them. Times are read and written here as whole frames
// (60 a second); the file keeps seconds.
//
// Every edit is one undo step: the whole JSON is kept before it (files are small). Edits that would
// break the format (two keys on one frame, a key past the end) are refused or adjusted here, so the
// panel can't write a file the converter rejects for that reason.

#pragma once

#include "duality/asset_pipeline/scenes/scene_file.h" // OrderedJson

#include <string>
#include <vector>

struct AnimationKeyRef
{
    int track, key;
    bool operator==(const AnimationKeyRef &o) const { return track == o.track && key == o.key; }
};

struct AnimationTrackInfo
{
    std::string node, type, member; // member: the property's or the method's name
    bool method = false, step = false;
};

struct AnimationKeyInfo
{
    int frame = 0;
    OrderedJson value; // null on a method track
    std::string trans = "Linear", ease = "InOut"; // the curve to the next key; the converter's defaults
};

class AnimationFile
{
public:
    static constexpr int FPS = 60;
    static const std::vector<std::string> &transNames(); // Linear, Sine, ... as the file writes them
    static const std::vector<std::string> &easeNames();

    // A file's text; false, with `error`, if it isn't JSON with an "animations" list.
    bool loadText(const std::string &path, const std::string &text, std::string &error);
    // A new file with one animation, "Animation", a second long. Unsaved: isDirty().
    void create(const std::string &path);
    // Writes text() to path(); false, with `error`, if that fails.
    bool save(std::string &error);
    const std::string &path() const { return path_; }
    std::string text() const; // the canonical text: one key a line
    bool isDirty() const { return dirty_; }
    uint64_t revision() const { return revision_; } // counts changes, undo and redo included

    int animationCount() const;
    std::string animationName(int a) const;
    int animationIndex(const std::string &name) const; // -1: none
    int length(int a) const; // frames
    bool loops(int a) const;
    int trackCount(int a) const;
    AnimationTrackInfo track(int a, int t) const;
    std::vector<AnimationKeyInfo> keys(int a, int t) const;
    int trackIndex(int a, const std::string &node, const std::string &member) const; // -1: none

    // Edits, each one undo step; false (nothing changed) if it isn't possible.
    int addAnimation(const std::string &name); // its index; -1 if the name is taken or empty
    bool renameAnimation(int a, const std::string &name);
    bool removeAnimation(int a);
    bool setLength(int a, int frames); // keys past the new end are removed
    bool setLoop(int a, bool loop);
    // A track with its first key (a track needs one; `value` null for a method). Its index; -1 if that
    // member has a track already.
    int addTrack(int a, const AnimationTrackInfo &track, int frame, const OrderedJson &value);
    bool removeTrack(int a, int t);
    bool setStep(int a, int t, bool step);
    // A key at `frame` with `value` (null on a method track): replaces the key on that frame.
    bool setKey(int a, int t, int frame, const OrderedJson &value);
    // The Inspector's key button: setKey on the node's track for `property`, made if it isn't there.
    bool keyProperty(int a, const std::string &node, const std::string &type, const std::string &property,
                     int frame, const OrderedJson &value);
    // Moves keys by `frames`, kept inside 0 .. length; a moved key on the frame of one that isn't moved
    // replaces it. False if none moved.
    bool moveKeys(int a, const std::vector<AnimationKeyRef> &keys, int frames);
    bool removeKeys(int a, const std::vector<AnimationKeyRef> &keys);
    bool setCurve(int a, const std::vector<AnimationKeyRef> &keys, const std::string &trans, const std::string &ease);
    bool setKeyValue(int a, AnimationKeyRef key, const OrderedJson &value);

    bool canUndo() const { return !past_.empty(); }
    bool canRedo() const { return !future_.empty(); }
    void undo();
    void redo();

private:
    OrderedJson &animation(int a) { return doc_["animations"][size_t(a)]; }
    const OrderedJson &animation(int a) const { return doc_["animations"][size_t(a)]; }
    bool validAnimation(int a) const { return a >= 0 && a < animationCount(); }
    bool validTrack(int a, int t) const { return validAnimation(a) && t >= 0 && t < trackCount(a); }
    void begin();  // keeps the JSON for undo, before an edit
    void changed(); // after an edit, undo or redo

    std::string path_;
    OrderedJson doc_;
    std::vector<OrderedJson> past_, future_;
    std::string savedText_;
    bool dirty_ = false;
    uint64_t revision_ = 0;
};
