#include "editor/document/node_clipboard.h"

#include "editor/document/scene_paths.h"

namespace {

// A path as connections and "parent" write it ("." the scene's root) -> from the root ("").
std::string absolute(const std::string &p) { return p == "." ? "" : p; }

// `path` (from the scene's root) relative to the branch at `from`: "." for the branch itself.
std::string relative(const std::string &path, const std::string &from)
{
    if (path == from)
        return ".";
    return from.empty() ? path : path.substr(from.size() + 1);
}

// Back: a path relative to the branch, now at `at`, from the scene's root, as written.
std::string placed(const std::string &rel, const std::string &at)
{
    const std::string path = rel == "." ? at : (at.empty() ? rel : at + "/" + rel);
    return path.empty() ? "." : path;
}

std::string text(const OrderedJson &o, const char *key)
{
    return o.is_object() && o.contains(key) && o[key].is_string() ? o[key].get<std::string>() : "";
}

} // namespace

std::string copyNodeBranch(const SceneFile &file, int node)
{
    const std::string from = scene_paths::pathOf(file, node);
    OrderedJson out = OrderedJson::object();
    out["dualityNodes"] = 1;
    out["nodes"] = OrderedJson::array();
    for (int i : scene_paths::subtree(file, node))
    {
        OrderedJson e = file.nodes[size_t(i)].value;
        if (i == node)
            e.erase("parent");
        else
            e["parent"] = relative(absolute(text(e, "parent")), from);
        out["nodes"].push_back(e);
    }
    out["connections"] = OrderedJson::array();
    for (const SceneFileEntry &c : file.connections)
    {
        const std::string a = absolute(text(c.value, "from")), b = absolute(text(c.value, "to"));
        if (scene_paths::isInside(a, from) && scene_paths::isInside(b, from))
        {
            OrderedJson copy = c.value;
            copy["from"] = relative(a, from);
            copy["to"] = relative(b, from);
            out["connections"].push_back(copy);
        }
    }
    return out.dump(2);
}

std::optional<NodeBranch> readNodeBranch(const std::string &clipboard)
{
    const OrderedJson j = OrderedJson::parse(clipboard, nullptr, false);
    if (!j.is_object() || !j.contains("dualityNodes") || !j.contains("nodes") || !j["nodes"].is_array() ||
        j["nodes"].empty() || !j["nodes"][0].is_object() || text(j["nodes"][0], "name").empty())
        return std::nullopt;
    NodeBranch b;
    for (const OrderedJson &n : j["nodes"])
        if (n.is_object())
            b.nodes.push_back({{}, false, n});
    if (j.contains("connections") && j["connections"].is_array())
        for (const OrderedJson &c : j["connections"])
            if (c.is_object())
                b.connections.push_back({{}, false, c});
    return b;
}

void PasteNodesCommand::change(SceneFile &file)
{
    if (parent_ < 0 || parent_ >= int(file.nodes.size()) || branch_.nodes.empty())
        return;
    const std::string parentPath = scene_paths::pathOf(file, parent_);
    name_ = scene_paths::uniqueChildName(file, parent_, text(branch_.nodes[0].value, "name"));
    const std::string at = parentPath.empty() ? name_ : parentPath + "/" + name_;

    std::vector<SceneFileEntry> entries = branch_.nodes;
    entries[0].value["name"] = name_;
    entries[0].value["parent"] = parentPath.empty() ? "." : parentPath;
    for (size_t i = 1; i < entries.size(); ++i)
        entries[i].value["parent"] = placed(text(entries[i].value, "parent"), at);
    const int index = scene_paths::insertionIndex(file, parent_);
    file.nodes.insert(file.nodes.begin() + index, entries.begin(), entries.end());

    for (SceneFileEntry c : branch_.connections)
    {
        c.value["from"] = placed(text(c.value, "from"), at);
        c.value["to"] = placed(text(c.value, "to"), at);
        file.connections.push_back(c);
    }
    selectAfter_ = index;
}
