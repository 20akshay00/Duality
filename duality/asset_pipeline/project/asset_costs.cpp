#include "duality/asset_pipeline/project/asset_costs.h"

#include "third_party/nlohmann/json.hpp"

using json = nlohmann::ordered_json;

std::string assetCostsJson(const AssetCosts &costs)
{
    json doc = {{"textures", json::object()}, {"meshes", json::object()}};
    for (const auto &[name, t] : costs.textures)
        doc["textures"][name] = {int(t.format), t.width, t.height, t.frames, t.paletteColours};
    for (const auto &[name, m] : costs.meshes)
        doc["meshes"][name] = {{"polygons", m.polygons}, {"vertices", m.vertices}, {"materials", m.surfaceMaterials}};
    return doc.dump(1) + "\n";
}

bool parseAssetCosts(const std::string &text, AssetCosts &out)
{
    const json doc = json::parse(text, nullptr, false);
    if (doc.is_discarded() || !doc.is_object())
        return false;
    try
    {
        const json textures = doc.value("textures", json::object()), meshes = doc.value("meshes", json::object());
        for (const auto &[name, t] : textures.items())
            out.textures[name] = {TexelFormat(t.at(0).get<int>()), t.at(1).get<int>(), t.at(2).get<int>(),
                                  t.at(3).get<int>(), t.at(4).get<int>()};
        for (const auto &[name, m] : meshes.items())
            out.meshes[name] = {m.at("polygons").get<int>(), m.at("vertices").get<int>(),
                                m.at("materials").get<std::vector<std::string>>()};
    }
    catch (const json::exception &)
    {
        return false;
    }
    return true;
}

std::string assetCostsPath(const std::string &cppPath)
{
    const std::string suffix = ".cpp";
    const bool cpp = cppPath.size() > suffix.size() && cppPath.compare(cppPath.size() - suffix.size(), suffix.size(), suffix) == 0;
    return (cpp ? cppPath.substr(0, cppPath.size() - suffix.size()) : cppPath) + ".costs.json";
}
