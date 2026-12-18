// RuntimeKeyframes: a game's keyframe animations (animations/*.anim.json) converted while the program
// runs, instead of compiled in from the generated keyframes.cpp: the editor's twin of the keyframe run
// (keyframe_converter.h), as RuntimeMaps is the map converter's. Each library's animations join the list
// KeyframeAnimation::find searches, for as long as this object holds them, so an AnimationPlayer in the
// editor's preview plays them as the game would.
//
// A library can be replaced by text not yet saved (the Animation panel's edits); one whose file has
// errors holds no animations until it converts again.
//
// Replace or destroy a library only while no player is playing one of its animations (a player keeps
// a pointer): the editor rebuilds its preview after each change.

#pragma once

#include "duality/asset_pipeline/scenes/keyframe_converter.h"

#include <map>
#include <memory>
#include <string>
#include <vector>

class RuntimeKeyframes
{
public:
    RuntimeKeyframes();
    RuntimeKeyframes(const RuntimeKeyframes &) = delete;
    RuntimeKeyframes &operator=(const RuntimeKeyframes &) = delete;
    ~RuntimeKeyframes();

    // Every .anim.json under `root` (the game's animations/ folder), replacing what it held. Files with
    // errors are left out, their messages added to `errors`.
    void loadFolder(const std::string &root, std::vector<std::string> &errors);
    // One library from `text` (`path` names it in messages). False, with `errors`, if it doesn't convert:
    // the library then holds nothing.
    bool setLibrary(const std::string &library, const std::string &path, const std::string &text,
                    std::vector<std::string> &errors);
    void clear();

    // A library's animations as the converter made them, in the file's order; nullptr if it has none.
    const std::vector<ConvertedKeyframeAnimation> *library(const std::string &library) const;
    // An animation by its whole name ("intro/Open"); nullptr if there's none.
    const KeyframeAnimation *find(const std::string &name) const;

private:
    struct Library;
    std::map<std::string, std::unique_ptr<Library>> libraries_;
};
