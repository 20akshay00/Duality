#include "editor/document/open_scenes/scene_document.h"

#include <algorithm>
#include <array>
#include <map>

#include "duality/asset_pipeline/project/utf8_path.h"
#include "editor/document/scene_queries/scene_paths.h"

#include <filesystem>
#include <fstream>
#include <sstream>

bool SceneDocument::load(const std::string &path, std::string &error)
{
    std::ifstream in(utf8Path(path), std::ios::binary);
    std::stringstream text;
    text << in.rdbuf();
    if (!in)
    {
        error = path + ": can't read it";
        return false;
    }
    return loadText(path, text.str(), error);
}

bool SceneDocument::loadText(const std::string &path, const std::string &text, std::string &error)
{
    SceneFile file;
    if (!readSceneFile(text, file, error))
    {
        error = path + ": " + error;
        return false;
    }
    path_ = path;
    file_ = std::move(file);
    history_ = UndoHistory();
    select(file_.nodes.empty() ? -1 : 0);
    revision_++;
    return true;
}

bool SceneDocument::save(std::string &error)
{
    if (!isDirty())
        return true; // unchanged: the file stays exactly as it is
    if (untitled())
    {
        error = "the scene has no file yet: save it as a name";
        return false;
    }
    return writeTo(path_, error);
}

bool SceneDocument::saveAs(const std::string &path, std::string &error)
{
    if (file_.nodes.empty())
    {
        error = "the scene has no root node yet";
        return false;
    }
    if (!writeTo(path, error))
        return false;
    path_ = path;
    return true;
}

bool SceneDocument::writeTo(const std::string &path, std::string &error)
{
    const std::string &text = this->text();
    const std::filesystem::path target = utf8Path(path);
    const std::filesystem::path temporary = utf8Path(path + ".saving");
    {
        std::ofstream out(temporary, std::ios::binary);
        out << text;
        if (!out)
        {
            error = path + ": can't write it";
            return false;
        }
    }
    // Written in full first, then put in place: a failed write never leaves half a scene.
    std::error_code ec;
    std::filesystem::rename(temporary, target, ec);
    if (ec)
    {
        error = path + ": can't replace it (" + ec.message() + ")";
        return false;
    }
    history_.markSaved();
    return true;
}

std::string SceneDocument::tabName() const
{
    if (!untitled())
        return sceneName();
    return file_.nodes.empty() ? "[empty]" : "[unsaved]";
}

std::string SceneDocument::sceneName() const
{
    std::string name = utf8Text(utf8Path(path_).filename());
    const std::string suffix = ".scene.json";
    if (name.size() > suffix.size() && name.compare(name.size() - suffix.size(), suffix.size(), suffix) == 0)
        name.resize(name.size() - suffix.size());
    return name;
}

const std::string &SceneDocument::text() const
{
    if (textRevision_ != revision_)
    {
        text_ = writeSceneFile(file_);
        textRevision_ = revision_;
    }
    return text_;
}

void SceneDocument::execute(std::unique_ptr<SceneCommand> command)
{
    // A command that changes nothing (a node dropped where it already was) leaves no
    // undo step and doesn't mark the scene changed. The text before is usually kept already
    // (text()), so a command costs one writing of the scene, not two.
    text();
    if (nodeRefs_.isNodeRef && command->movesNodes())
        command = std::make_unique<FollowNodeRefsCommand>(std::move(command), nodeRefs_);
    command->apply(file_);
    std::string after = writeSceneFile(file_);
    if (after == text_)
    {
        command->revert(file_); // exactly as it was (SceneCommand's rule): text_ still holds
        return;
    }
    const int select = command->selectAfter();
    history_.push(std::move(command));
    revision_++;
    text_ = std::move(after);
    textRevision_ = revision_;
    if (select >= 0)
        this->select(select);
    keepSelectionValid();
}

void SceneDocument::keepSelectionValid()
{
    if (selected >= nodeCount())
        select(nodeCount() > 0 ? 0 : -1);
    if (nodeCount() != countAtSelection_)
        alsoSelected.clear();
    countAtSelection_ = nodeCount();
}

std::vector<int> SceneDocument::selection() const
{
    std::vector<int> out;
    if (selected >= 0 && selected < nodeCount() && selectedInner.empty())
        out.push_back(selected);
    for (int n : alsoSelected)
        if (n >= 0 && n < nodeCount() && std::find(out.begin(), out.end(), n) == out.end())
            out.push_back(n);
    return out;
}

bool SceneDocument::isSelected(int node) const
{
    return (node == selected && selectedInner.empty()) ||
           std::find(alsoSelected.begin(), alsoSelected.end(), node) != alsoSelected.end();
}

void SceneDocument::toggleSelected(int node)
{
    std::vector<int> now = selection();
    auto at = std::find(now.begin(), now.end(), node);
    if (at != now.end())
        now.erase(at);
    else
        now.insert(now.begin(), node);
    selectMany(now);
}

void SceneDocument::selectMany(const std::vector<int> &nodes)
{
    select(nodes.empty() ? -1 : nodes[0]);
    alsoSelected.assign(nodes.size() > 1 ? nodes.begin() + 1 : nodes.end(), nodes.end());
    countAtSelection_ = nodeCount();
}

bool SceneDocument::undo()
{
    const bool done = history_.undo(file_);
    revision_ += done;
    keepSelectionValid();
    return done;
}

bool SceneDocument::redo()
{
    const bool done = history_.redo(file_);
    revision_ += done;
    if (done && history_.nextUndo() && history_.nextUndo()->selectAfter() >= 0)
        select(history_.nextUndo()->selectAfter());
    keepSelectionValid();
    return done;
}

std::string SceneDocument::nodeName(int index) const
{
    const OrderedJson &n = node(index);
    return n.contains("name") && n["name"].is_string() ? n["name"].get<std::string>() : "";
}

std::string SceneDocument::nodeType(int index) const
{
    const OrderedJson &n = node(index);
    if (n.contains("type") && n["type"].is_string())
        return n["type"];
    if (n.contains("instance") && n["instance"].is_string())
        return "instance: " + n["instance"].get<std::string>();
    return "";
}

std::string SceneDocument::nodePath(int index) const
{
    if (index <= 0)
        return "";
    const OrderedJson &n = node(index);
    std::string parent = n.contains("parent") && n["parent"].is_string() ? n["parent"].get<std::string>() : ".";
    return parent == "." ? nodeName(index) : parent + "/" + nodeName(index);
}

const std::vector<SceneDocument::NodeLinks> &SceneDocument::links() const
{
    if (linksRevision_ == revision_ && links_.size() == size_t(nodeCount()))
        return links_;
    const int count = nodeCount();
    std::vector<std::string> parents(size_t(count), ".");
    // Each path's first two nodes (a node isn't its own parent, so the second one stands in).
    std::map<std::string, std::array<int, 2>> nodesAt;
    for (int i = 1; i < count; i++)
    {
        const OrderedJson &n = node(i);
        if (n.contains("parent") && n["parent"].is_string())
            parents[size_t(i)] = n["parent"].get<std::string>();
        const std::string &parent = parents[size_t(i)];
        const std::string &name = nodeName(i);
        auto [at, added] = nodesAt.try_emplace(parent == "." ? name : parent + "/" + name, std::array<int, 2>{i, -1});
        if (!added && at->second[1] < 0)
            at->second[1] = i;
    }
    links_.assign(size_t(count), NodeLinks{});
    for (int i = 1; i < count; i++)
    {
        NodeLinks &l = links_[size_t(i)];
        const std::string &parent = parents[size_t(i)];
        const auto at = parent == "." ? nodesAt.end() : nodesAt.find(parent);
        if (parent == ".")
            l.parent = 0;
        else if (at != nodesAt.end() && (at->second[0] != i || at->second[1] >= 0))
            l.parent = at->second[0] != i ? at->second[0] : at->second[1];
        if (parent == "." || (at != nodesAt.end() && l.parent >= 0))
            continue;
        // Inside an instance: that instance, and the path there ("" when a node of
        // this file has the path after all: the root's "", or the node itself).
        std::string inner;
        const int owner = scene_paths::owner(file_, parent, inner);
        if (l.parent < 0)
            l.parent = owner != i ? owner : -1;
        if (parent != "" && at == nodesAt.end())
            l.innerParent = inner;
    }
    for (int i = 1; i < count; i++)
        if (const NodeLinks &l = links_[size_t(i)]; l.parent >= 0 && l.innerParent.empty())
            links_[size_t(l.parent)].children.push_back(i);
    linksRevision_ = revision_;
    return links_;
}

int SceneDocument::parentOf(int index) const
{
    return index <= 0 || index >= nodeCount() ? -1 : links()[size_t(index)].parent;
}

std::string SceneDocument::innerParentOf(int index) const
{
    return index <= 0 || index >= nodeCount() ? "" : links()[size_t(index)].innerParent;
}

std::vector<int> SceneDocument::childrenOf(int index) const
{
    if (index >= 0 && index < nodeCount())
        return links()[size_t(index)].children;
    std::vector<int> out; // -1: the nodes whose parent is missing
    for (int i = 1; i < nodeCount(); i++)
        if (parentOf(i) == index && innerParentOf(i).empty())
            out.push_back(i);
    return out;
}

std::vector<int> SceneDocument::childrenInside(int instance, const std::string &inner) const
{
    return scene_paths::childrenAt(file_, scene_paths::placePath(file_, instance, inner));
}

std::vector<int> SceneDocument::siblingsOf(int index) const
{
    const int parent = parentOf(index);
    return parent < 0 ? std::vector<int>{} : childrenInside(parent, innerParentOf(index));
}

std::string SceneDocument::renameProblem(int index, const std::string &name) const
{
    if (name.empty())
        return "a name can't be empty";
    if (name == "." || name == ".." || name.find('/') != std::string::npos)
        return "'.', '..' and '/' are path syntax";
    if (index > 0)
        for (int sibling : siblingsOf(index))
            if (sibling != index && nodeName(sibling) == name)
                return "a sibling is already called '" + name + "'";
    return "";
}

int SceneDocument::nodeAtPath(const std::string &path) const
{
    for (int i = 0; i < nodeCount(); i++)
        if (nodePath(i) == path)
            return i;
    return -1;
}

int SceneDocument::ownerOf(const std::string &path, std::string &inner) const
{
    return scene_paths::owner(file_, path, inner);
}

std::string SceneDocument::selectedPath() const
{
    if (selected < 0 || selected >= nodeCount())
        return "";
    const std::string own = nodePath(selected);
    if (selectedInner.empty())
        return own;
    return own.empty() ? selectedInner : own + "/" + selectedInner;
}
