#include "editor/project/node_types/scene_warnings.h"

#include "duality/asset_pipeline/scenes/configuration_warnings.h"
#include "editor/document/scene_queries/node_values.h"

std::vector<std::vector<std::string>> sceneWarnings(const SceneDocument &doc, const TypeCatalog &catalog,
                                                    const SceneTextSource &sources)
{
    std::vector<NodeValues> values;
    for (int i = 0; i < doc.nodeCount(); ++i)
        values.push_back(resolveNodeValues(doc.file(), i, "", sources));
    const IsA isA = [&](const std::string &type, const std::string &base) { return catalog.isA(type, base); };

    std::vector<std::vector<std::string>> out(size_t(doc.nodeCount()));
    for (int i = 0; i < doc.nodeCount(); ++i)
    {
        const NodeValues &v = values[size_t(i)];
        WarningNode n;
        n.type = v.type;
        n.props = v.inherited.is_object() ? v.inherited : OrderedJson::object();
        if (v.own.is_object())
            for (auto it = v.own.begin(); it != v.own.end(); ++it)
                n.props[it.key()] = it.value(); // this file's over the instanced scenes'
        n.childrenKnown = v.instanceOf.empty();
        if (const int parent = doc.parentOf(i); parent >= 0)
            n.parentType = doc.innerParentOf(i).empty()
                               ? values[size_t(parent)].type
                               : resolveNodeValues(doc.file(), parent, doc.innerParentOf(i), sources).type;
        for (int child : doc.childrenOf(i))
        {
            n.childTypes.push_back(values[size_t(child)].type);
            n.childNames.push_back(doc.nodeName(child));
        }
        out[size_t(i)] = configurationWarnings(n, isA);
    }
    return out;
}
