#include "editor/project/builds/remote_scene.h"

using OrderedJson = nlohmann::ordered_json;

namespace {

RemoteNode nodeFrom(const OrderedJson &j)
{
    RemoteNode n;
    n.id = j.value("id", uint64_t(0));
    n.name = j.value("name", std::string());
    n.type = j.value("type", std::string());
    n.engine = j.value("engine", std::string());
    if (j.contains("children") && j["children"].is_array())
        for (const OrderedJson &c : j["children"])
            n.children.push_back(nodeFrom(c));
    return n;
}

bool pathTo(const RemoteNode &node, uint64_t id, std::string &path)
{
    if (node.id == id)
    {
        path = node.name;
        return true;
    }
    for (const RemoteNode &c : node.children)
        if (pathTo(c, id, path))
        {
            path = node.name + "/" + path;
            return true;
        }
    return false;
}

} // namespace

std::vector<std::string> GamePlace::hostArguments(bool twoPlayers) const
{
    std::vector<std::string> out;
    if (!scenes.empty() && !twoPlayers)
        out.insert(out.end(), {"--scene", scenes[0]});
    if (scenes.size() > 1 && !twoPlayers)
        out.insert(out.end(), {"--scene-other", scenes[1]});
    if (window)
    {
        out.push_back("--window");
        for (int number : *window)
            out.push_back(std::to_string(number));
    }
    return out;
}

std::vector<std::string> RemoteScene::requests(uint64_t now)
{
    std::vector<std::string> out;
    // An answer lost (the game was busy restarting a scene, F5): ask again.
    if (treeOut_ && now - treeAsked_ > ANSWER_TIMEOUT_MILLIS)
        treeOut_ = false;
    if (nodeOut_ && now - nodeAsked_ > ANSWER_TIMEOUT_MILLIS)
        nodeOut_ = false;

    if (!treeOut_ && (!hasTree_ || now - treeAnswered_ >= TREE_MILLIS))
    {
        out.push_back(OrderedJson{{"ask", "tree"}}.dump());
        treeOut_ = true;
        treeAsked_ = now;
    }
    // Edits go at once; each answers with the node's values, so it counts as the node's request.
    for (std::string &e : edits_)
        out.push_back(std::move(e));
    if (!edits_.empty())
    {
        nodeOut_ = true;
        nodeAsked_ = now;
    }
    edits_.clear();
    if (selected_ && !nodeOut_ && (newSelection_ || now - nodeAnswered_ >= NODE_MILLIS))
    {
        newSelection_ = false;
        out.push_back(OrderedJson{{"ask", "node"}, {"id", selected_}}.dump());
        nodeOut_ = true;
        nodeAsked_ = now;
    }
    return out;
}

void RemoteScene::receive(const std::string &answer)
{
    const OrderedJson a = OrderedJson::parse(answer, nullptr, false);
    if (!a.is_object())
        return;
    if (a.contains("tree") && a["tree"].is_array())
    {
        roots_.clear();
        for (const OrderedJson &r : a["tree"])
            roots_.push_back(nodeFrom(r));
        hasTree_ = true;
        treeOut_ = false;
        treeAnswered_ = treeAsked_;
        return;
    }
    if (a.contains("scenes") && a["scenes"].is_array())
    {
        GamePlace place;
        for (const OrderedJson &name : a["scenes"])
            if (name.is_string())
                place.scenes.push_back(name.get<std::string>());
        if (a.contains("window") && a["window"].is_array() && a["window"].size() == 4 &&
            a["window"][2].is_number_integer() && a["window"][2] > 0) // no width: the window wasn't open yet
            place.window = a["window"].get<std::array<int, 4>>();
        place_ = std::move(place);
        return;
    }
    if (!a.contains("node"))
        return;
    nodeOut_ = false;
    nodeAnswered_ = nodeAsked_;
    if (a["node"] != selected_)
        return; // an answer about the node selected before
    RemoteNodeValues v;
    v.gone = a.value("gone", false);
    v.type = a.value("type", std::string());
    if (a.contains("values") && a["values"].is_object())
        v.values = a["values"];
    if (a.contains("readOnly") && a["readOnly"].is_array())
        for (const OrderedJson &name : a["readOnly"])
            if (name.is_string())
                v.readOnly.insert(name.get<std::string>());
    // An edit's refusal stays shown until the next edit's answer, through the refreshes between.
    if (a.contains("edited"))
        v.error = a.contains("error") && a["error"].is_string() ? a["error"].get<std::string>() : "";
    else if (values_)
        v.error = values_->error;
    values_ = std::move(v);
}

void RemoteScene::clear() { *this = RemoteScene(); }

void RemoteScene::select(uint64_t id)
{
    if (id == selected_)
        return;
    selected_ = id;
    values_.reset();
    edits_.clear();
    nodeOut_ = false; // the answer still out is about the other node: ask for this one now
    newSelection_ = true;
}

void RemoteScene::set(const std::string &property, const OrderedJson &value)
{
    if (!selected_)
        return;
    edits_.push_back(OrderedJson{{"ask", "set"}, {"id", selected_}, {"property", property}, {"value", value}}.dump());
}

std::string RemoteScene::selectedPath() const
{
    std::string path;
    for (const RemoteNode &r : roots_)
        if (pathTo(r, selected_, path))
            return path;
    return "";
}
