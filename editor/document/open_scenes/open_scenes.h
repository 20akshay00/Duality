// OpenScenes: the scenes open in the editor (one tab each) and which one is active.
// The panels (tree, inspector) show the active one.

#pragma once

#include "editor/document/open_scenes/scene_document.h"

#include <memory>
#include <string>
#include <vector>

class OpenScenes
{
public:
    // The open scene with this file (already open: made active), or opened from it.
    // nullptr, with a message, if it can't be read.
    SceneDocument *open(const std::string &path, std::string &error);
    // A new untitled scene (no file, no root), made active.
    SceneDocument &openUntitled();
    // For every scene opened from now on (SceneDocument::setNodeRefSource).
    void setNodeRefSource(NodeRefSource source) { nodeRefs_ = std::move(source); }
    void close(SceneDocument &doc); // unsaved changes are the caller's to ask about

    int count() const { return int(docs_.size()); }
    SceneDocument &at(int index) { return *docs_[size_t(index)]; }
    SceneDocument *find(const std::string &path); // never an untitled one

    SceneDocument *active() { return active_; }
    void activate(SceneDocument &doc) { active_ = &doc; }
    bool anyDirty() const;

private:
    std::vector<std::unique_ptr<SceneDocument>> docs_;
    SceneDocument *active_ = nullptr;
    NodeRefSource nodeRefs_;
};
