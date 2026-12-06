#include "editor/document/tree_edits/branch_scene.h"

#include "editor/document/scene_queries/scene_paths.h"
#include "editor/document/tree_edits/node_clipboard.h"

#include <algorithm>

namespace {

std::string text(const OrderedJson &o, const char *key)
{
    return o.is_object() && o.contains(key) && o[key].is_string() ? o[key].get<std::string>() : "";
}

std::string absolute(const std::string &p) { return p == "." ? "" : p; }

// A path inside a scene placed at `at` in this one ("." -> at).
std::string placed(const std::string &p, const std::string &at)
{
    const std::string inner = absolute(p);
    const std::string path = inner.empty() ? at : (at.empty() ? inner : at + "/" + inner);
    return path.empty() ? "." : path;
}

// `over`'s keys over `base`'s.
OrderedJson merged(OrderedJson base, const OrderedJson &over)
{
    if (!base.is_object())
        base = OrderedJson::object();
    if (over.is_object())
        for (auto it = over.begin(); it != over.end(); ++it)
            base[it.key()] = it.value();
    return base;
}

} // namespace

std::string branchSceneText(const SceneFile &file, int node)
{
    const std::optional<NodeBranch> branch = readNodeBranch(copyNodeBranch(file, node));
    SceneFile scene;
    if (!branch)
        return writeSceneFile(scene);
    scene.nodes = branch->nodes;
    scene.nodes[0].comments.clear();
    scene.connections = branch->connections;
    return writeSceneFile(scene);
}

void SaveBranchAsSceneCommand::change(SceneFile &file)
{
    if (node_ <= 0 || node_ >= int(file.nodes.size()))
        return; // the root is the scene already
    const std::string root = scene_paths::pathOf(file, node_);
    const std::vector<int> branch = scene_paths::subtree(file, node_);

    // The node becomes the instance; its descendants go (they are in the new scene).
    SceneFileEntry instance = file.nodes[size_t(node_)];
    const OrderedJson old = instance.value;
    instance.value = OrderedJson::object();
    instance.value["name"] = old["name"];
    instance.value["instance"] = scene_;
    if (old.contains("parent"))
        instance.value["parent"] = old["parent"];
    for (auto it = branch.rbegin(); it != branch.rend(); ++it)
        if (*it != node_)
            file.nodes.erase(file.nodes.begin() + *it);
    file.nodes[size_t(node_)] = instance;

    // Connections: inside the branch -> gone (in the new scene); with an inner node from
    // outside -> dropped; with the node itself -> kept.
    std::vector<SceneFileEntry> kept;
    for (const SceneFileEntry &c : file.connections)
    {
        const std::string a = absolute(text(c.value, "from")), b = absolute(text(c.value, "to"));
        const bool aIn = scene_paths::isInside(a, root), bIn = scene_paths::isInside(b, root);
        if (aIn && bIn)
            continue;
        if ((aIn && a != root) || (bIn && b != root))
        {
            ++dropped_;
            continue;
        }
        kept.push_back(c);
    }
    file.connections = kept;
    selectAfter_ = node_;
}

void MakeLocalCommand::change(SceneFile &file)
{
    SceneFile scene;
    std::string error;
    if (node_ < 0 || node_ >= int(file.nodes.size()) || !readSceneFile(sceneText_, scene, error) || scene.nodes.empty())
        return;
    const OrderedJson instance = file.nodes[size_t(node_)].value;
    const std::string at = scene_paths::pathOf(file, node_);
    const OrderedJson overrides = instance.contains("overrides") ? instance["overrides"] : OrderedJson::object();

    // The scene's root, in the instance's place, with its name.
    SceneFileEntry root = file.nodes[size_t(node_)];
    root.value = scene.nodes[0].value;
    root.value["name"] = instance["name"];
    if (instance.contains("parent"))
        root.value["parent"] = instance["parent"];
    else
        root.value.erase("parent");
    root.value["props"] = merged(root.value.contains("props") ? root.value["props"] : OrderedJson::object(),
                                 instance.contains("props") ? instance["props"] : OrderedJson::object());
    if (root.value["props"].empty())
        root.value.erase("props");
    file.nodes[size_t(node_)] = root;

    // Its other nodes, under it, each with its overrides.
    std::vector<SceneFileEntry> inner;
    for (size_t i = 1; i < scene.nodes.size(); ++i)
    {
        SceneFileEntry e = scene.nodes[i];
        const std::string parent = text(e.value, "parent");
        const std::string innerPath = absolute(parent).empty() ? text(e.value, "name") : absolute(parent) + "/" + text(e.value, "name");
        e.value["parent"] = placed(parent, at);
        if (overrides.contains(innerPath))
        {
            e.value["props"] = merged(e.value.contains("props") ? e.value["props"] : OrderedJson::object(), overrides[innerPath]);
        }
        inner.push_back(e);
    }
    file.nodes.insert(file.nodes.begin() + node_ + 1, inner.begin(), inner.end());

    for (SceneFileEntry c : scene.connections)
    {
        c.value["from"] = placed(text(c.value, "from"), at);
        c.value["to"] = placed(text(c.value, "to"), at);
        file.connections.push_back(c);
    }
    selectAfter_ = node_;
}
