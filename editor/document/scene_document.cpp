#include "editor/document/scene_document.h"

#include "editor/document/utf8_path.h"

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
    const std::string text = writeSceneFile(file_);
    const std::filesystem::path target = utf8Path(path_);
    const std::filesystem::path temporary = utf8Path(path_ + ".saving");
    {
        std::ofstream out(temporary, std::ios::binary);
        out << text;
        if (!out)
        {
            error = path_ + ": can't write it";
            return false;
        }
    }
    // Written in full first, then put in place: a failed write never leaves half a scene.
    std::error_code ec;
    std::filesystem::rename(temporary, target, ec);
    if (ec)
    {
        error = path_ + ": can't replace it (" + ec.message() + ")";
        return false;
    }
    history_.markSaved();
    return true;
}

std::string SceneDocument::sceneName() const
{
    std::string name = utf8Text(utf8Path(path_).filename());
    const std::string suffix = ".scene.json";
    if (name.size() > suffix.size() && name.compare(name.size() - suffix.size(), suffix.size(), suffix) == 0)
        name.resize(name.size() - suffix.size());
    return name;
}

void SceneDocument::execute(std::unique_ptr<SceneCommand> command)
{
    // A command that changes nothing (a node dropped where it already was) leaves no
    // undo step and doesn't mark the scene changed.
    const std::string before = writeSceneFile(file_);
    command->apply(file_);
    if (writeSceneFile(file_) == before)
    {
        command->revert(file_);
        return;
    }
    const int select = command->selectAfter();
    history_.push(std::move(command));
    revision_++;
    if (select >= 0)
        this->select(select);
    keepSelectionValid();
}

void SceneDocument::keepSelectionValid()
{
    if (selected >= nodeCount())
        select(nodeCount() > 0 ? 0 : -1);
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

int SceneDocument::parentOf(int index) const
{
    if (index <= 0)
        return -1;
    const OrderedJson &n = node(index);
    const std::string parent = n.contains("parent") && n["parent"].is_string() ? n["parent"].get<std::string>() : ".";
    if (parent == ".")
        return 0;
    for (int i = 1; i < nodeCount(); i++)
        if (i != index && nodePath(i) == parent)
            return i;
    return -1;
}

std::vector<int> SceneDocument::childrenOf(int index) const
{
    std::vector<int> out;
    for (int i = 1; i < nodeCount(); i++)
        if (parentOf(i) == index)
            out.push_back(i);
    return out;
}

std::string SceneDocument::renameProblem(int index, const std::string &name) const
{
    if (name.empty())
        return "a name can't be empty";
    if (name == "." || name == ".." || name.find('/') != std::string::npos)
        return "'.', '..' and '/' are path syntax";
    if (index > 0)
        for (int sibling : childrenOf(parentOf(index)))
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
    // The longest prefix of the path (whole names) that is a node of the file.
    std::string prefix = path;
    while (true)
    {
        const int node = nodeAtPath(prefix);
        if (node >= 0)
        {
            inner = prefix.size() == path.size() ? "" : path.substr(prefix.empty() ? 0 : prefix.size() + 1);
            // Only an instance has insides: a path below any other node is one this file doesn't have.
            if (!inner.empty() && !(this->node(node).contains("instance")))
                return -1;
            return node;
        }
        if (prefix.empty())
            return -1;
        const size_t slash = prefix.rfind('/');
        prefix = slash == std::string::npos ? "" : prefix.substr(0, slash);
    }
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
