#include "editor/document/scene_queries/process_modes.h"

#include "editor/document/scene_queries/kept_scene_files.h"
#include "editor/document/scene_queries/node_values.h"
#include "editor/document/scene_queries/scene_paths.h"

namespace {

const char *const KEY = "processMode";
const char *const INHERIT = "Inherit";

// The mode in `props`, or "" if it isn't there. An Inherit set by hand is returned: on an instance it takes
// back what the scene's root says.
std::string modeIn(const OrderedJson &props)
{
    const auto it = props.find(KEY);
    return it != props.end() && it->is_string() ? it->get<std::string>() : "";
}

// The node's own mode, "" for Inherit.
std::string ownMode(const SceneFile &file, int node, const process_modes::ModeOfScene &ofScene)
{
    const OrderedJson &entry = file.nodes[size_t(node)].value;
    std::string mode = entry.contains("props") && entry["props"].is_object() ? modeIn(entry["props"]) : "";
    if (mode.empty() && entry.contains("instance") && entry["instance"].is_string())
        mode = ofScene(entry["instance"].get<std::string>());
    return mode == INHERIT ? "" : mode;
}

} // namespace

namespace process_modes {

std::string ofSceneRoot(const std::string &sceneName, const SceneTextSource &sources)
{
    const std::optional<std::string> text = sources(sceneName);
    const std::shared_ptr<const SceneFile> scene = text ? keptSceneFile(sceneName, *text) : nullptr;
    if (!scene || scene->nodes.empty())
        return "";
    const NodeValues root = resolveNodeValues(*scene, 0, "", sources);
    const std::string own = modeIn(root.own);
    const std::string mode = own.empty() ? modeIn(root.inherited) : own;
    return mode == INHERIT ? "" : mode;
}

std::string differingFromParent(const SceneFile &file, int node, const ModeOfScene &ofScene)
{
    if (node < 0 || node >= int(file.nodes.size()))
        return "";
    const std::string mode = ownMode(file, node, ofScene);
    if (mode.empty()) // nearly every node: no walk up
        return "";
    const std::vector<int> chain = scene_paths::selfAndAncestors(file, node);
    std::string above;
    for (size_t i = 1; i < chain.size() && above.empty(); i++)
        above = ownMode(file, chain[i], ofScene);
    return mode == (above.empty() ? "Pausable" : above) ? "" : mode;
}

} // namespace process_modes
