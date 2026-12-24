#include "editor/document/tree_edits/follow_node_refs_command.h"

#include "editor/document/scene_queries/node_values.h"
#include "editor/document/scene_queries/scene_paths.h"

namespace {

struct FoundRef
{
    std::string node;  // the file's node holding the value: its path from the root
    std::string inner; // the node inside that instance, "" for the node itself
    std::string property;
    std::string target; // the node it names, from the root
};

std::string joined(const std::string &path, const std::string &inner)
{
    return inner.empty() ? path : path.empty() ? inner : path + "/" + inner;
}

// The values this file sets on node `node` (or on `inner` inside it) that are NodeRefs and lead to a node.
void findIn(const SceneFile &file, int node, const std::string &inner, const OrderedJson &values,
            const NodeRefSource &source, std::vector<FoundRef> &out)
{
    if (!values.is_object())
        return;
    std::string type; // looked up at the first text value: most nodes have none
    for (const auto &[property, value] : values.items())
    {
        if (!value.is_string() || value.get<std::string>().empty())
            continue;
        if (type.empty())
            type = resolveNodeValues(file, node, inner, source.scenes).type;
        if (type.empty())
            return;
        if (!source.isNodeRef(type, property))
            continue;
        const std::string path = scene_paths::pathOf(file, node);
        const auto target = scene_paths::pathFrom(joined(path, inner), value.get<std::string>());
        std::string rest;
        if (target && scene_paths::owner(file, *target, rest) >= 0)
            out.push_back({path, inner, property, *target});
    }
}

std::vector<FoundRef> findRefs(const SceneFile &file, const NodeRefSource &source)
{
    std::vector<FoundRef> out;
    for (int i = 0; i < int(file.nodes.size()); i++)
    {
        const OrderedJson &node = file.nodes[size_t(i)].value;
        if (node.contains("props"))
            findIn(file, i, "", node["props"], source, out);
        if (node.contains("overrides") && node["overrides"].is_object())
            for (const auto &[inner, values] : node["overrides"].items())
                findIn(file, i, inner, values, source, out);
    }
    return out;
}

OrderedJson &valueAt(SceneFile &file, int node, const std::string &inner, const std::string &property)
{
    OrderedJson &entry = file.nodes[size_t(node)].value;
    return inner.empty() ? entry["props"][property] : entry["overrides"][inner][property];
}

} // namespace

void FollowNodeRefsCommand::apply(SceneFile &file)
{
    const std::vector<FoundRef> refs = findRefs(file, source_);
    command_->apply(file);
    rewritten_.clear();
    for (const FoundRef &ref : refs)
    {
        const std::string holder = command_->pathAfter(ref.node);
        const int node = scene_paths::find(file, holder);
        if (node < 0)
            continue;
        const std::string from = joined(holder, ref.inner), target = command_->pathAfter(ref.target);
        OrderedJson &value = valueAt(file, node, ref.inner, ref.property);
        const std::string before = value.get<std::string>();
        if (scene_paths::pathFrom(from, before) == target)
            continue; // still leads there: kept as written
        value = scene_paths::relativePath(from, target);
        rewritten_.push_back({node, ref.inner, ref.property, before});
    }
}

void FollowNodeRefsCommand::revert(SceneFile &file)
{
    for (const Rewritten &r : rewritten_)
        valueAt(file, r.node, r.inner, r.property) = r.before;
    command_->revert(file);
}
