#include "duality/asset_pipeline/scenes/runtime_keyframes.h"

#include "duality/asset_pipeline/project/text_file.h"
#include "duality/core/hash.h"

// What keyframes.cpp would define for one file. The pointers in tracks and animations point into
// `converted`, which isn't changed after they are made.
struct RuntimeKeyframes::Library
{
    std::vector<ConvertedKeyframeAnimation> converted;
    std::vector<std::vector<KeyframeTrack>> tracks; // one list per animation
    std::vector<KeyframeAnimation> animations;
    std::vector<std::unique_ptr<KeyframeAnimationEntry>> entries;

    explicit Library(std::vector<ConvertedKeyframeAnimation> from) : converted(std::move(from))
    {
        tracks.reserve(converted.size());
        animations.reserve(converted.size());
        for (const ConvertedKeyframeAnimation &a : converted)
        {
            std::vector<KeyframeTrack> list;
            for (const ConvertedKeyframeTrack &t : a.tracks)
                list.push_back({t.path.c_str(), core::hashName(t.type.c_str()), core::hashName(t.member.c_str()),
                                t.kind, t.packed, t.keys.data(), int(t.keys.size())});
            tracks.push_back(std::move(list));
            animations.push_back({a.name.c_str(), core::hashName(a.name.c_str()), a.length, a.loop,
                                  tracks.back().empty() ? nullptr : tracks.back().data(), int(tracks.back().size())});
        }
        for (const KeyframeAnimation &a : animations)
            entries.push_back(std::make_unique<KeyframeAnimationEntry>(a));
    }
};

RuntimeKeyframes::RuntimeKeyframes() = default;
RuntimeKeyframes::~RuntimeKeyframes() = default;

void RuntimeKeyframes::clear() { libraries_.clear(); }

void RuntimeKeyframes::loadFolder(const std::string &root, std::vector<std::string> &errors)
{
    clear();
    for (const std::string &path : findKeyframeFiles(root))
    {
        std::string text;
        if (!readTextFile(path, text))
        {
            errors.push_back(path + ": error: can't be read");
            continue;
        }
        setLibrary(keyframeLibraryName(root, path), path, text, errors);
    }
}

bool RuntimeKeyframes::setLibrary(const std::string &library, const std::string &path, const std::string &text,
                                  std::vector<std::string> &errors)
{
    libraries_.erase(library); // its entries leave the list before the new ones join it
    std::vector<ConvertedKeyframeAnimation> converted;
    if (!parseKeyframeFile(path, text, library, converted, errors))
        return false;
    libraries_[library] = std::make_unique<Library>(std::move(converted));
    return true;
}

const std::vector<ConvertedKeyframeAnimation> *RuntimeKeyframes::library(const std::string &library) const
{
    auto it = libraries_.find(library);
    return it == libraries_.end() ? nullptr : &it->second->converted;
}

const KeyframeAnimation *RuntimeKeyframes::find(const std::string &name) const
{
    for (const auto &[library, l] : libraries_)
        for (const KeyframeAnimation &a : l->animations)
            if (name == a.name)
                return &a;
    return nullptr;
}
