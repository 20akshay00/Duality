#include "editor/document/open_scenes/open_scenes.h"

#include <algorithm>

SceneDocument *OpenScenes::open(const std::string &path, std::string &error)
{
    if (SceneDocument *doc = find(path))
    {
        active_ = doc;
        return doc;
    }
    auto doc = std::make_unique<SceneDocument>();
    if (!doc->load(path, error))
        return nullptr;
    doc->setNodeRefSource(nodeRefs_);
    docs_.push_back(std::move(doc));
    active_ = docs_.back().get();
    return active_;
}

SceneDocument &OpenScenes::openUntitled()
{
    docs_.push_back(std::make_unique<SceneDocument>());
    active_ = docs_.back().get();
    active_->setNodeRefSource(nodeRefs_);
    return *active_;
}

void OpenScenes::close(SceneDocument &doc)
{
    auto it = std::find_if(docs_.begin(), docs_.end(), [&](const auto &d) { return d.get() == &doc; });
    if (it == docs_.end())
        return;
    const size_t index = size_t(it - docs_.begin());
    docs_.erase(it);
    if (active_ == &doc) // the neighbour becomes active
        active_ = docs_.empty() ? nullptr : docs_[std::min(index, docs_.size() - 1)].get();
}

SceneDocument *OpenScenes::find(const std::string &path)
{
    if (path.empty())
        return nullptr;
    for (auto &d : docs_)
        if (d->path() == path)
            return d.get();
    return nullptr;
}

bool OpenScenes::anyDirty() const
{
    return std::any_of(docs_.begin(), docs_.end(), [](const auto &d) { return d->isDirty(); });
}
