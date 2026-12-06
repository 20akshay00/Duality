#include "duality/asset_pipeline/scenes/game_type_table.h"

#include "duality/nodes/object/registry.h"
#include "third_party/nlohmann/json.hpp"

#include <algorithm>
#include <cstring>

namespace {

// A type registered in this program under exactly this name (not a hash collision).
const TypeInfo *registered(const std::string &name)
{
    const TypeInfo *t = registry::find(name.c_str());
    return t && name == t->name ? t : nullptr;
}

std::vector<std::string> names(const nlohmann::json &list)
{
    std::vector<std::string> out;
    if (list.is_array())
        for (const nlohmann::json &item : list)
            if (item.is_object() && item.contains("name") && item["name"].is_string())
                out.push_back(item["name"]);
    return out;
}

} // namespace

bool GameTypeTable::read(const std::string &registryJson, std::string &error)
{
    nlohmann::json doc;
    try
    {
        doc = nlohmann::json::parse(registryJson);
    }
    catch (const nlohmann::json::parse_error &e)
    {
        error = std::string("registry.json: not JSON: ") + e.what();
        return false;
    }
    if (!doc.is_object() || !doc.contains("types") || !doc["types"].is_array())
    {
        error = "registry.json: expected { \"types\": [ ... ] }";
        return false;
    }
    for (const nlohmann::json &t : doc["types"])
    {
        if (!t.is_object() || !t.contains("name") || !t["name"].is_string())
            continue;
        GameType type;
        type.name = t["name"];
        type.base = t.contains("base") && t["base"].is_string() ? t["base"].get<std::string>() : "";
        type.properties = names(t.value("properties", nlohmann::json::array()));
        type.signals = names(t.value("signals", nlohmann::json::array()));
        type.methods = names(t.value("methods", nlohmann::json::array()));
        add(std::move(type));
    }
    return true;
}

const GameType *GameTypeTable::find(const std::string &name) const
{
    auto it = types_.find(name);
    return it == types_.end() ? nullptr : &it->second;
}

const TypeInfo *GameTypeTable::constructibleBase(const std::string &name) const
{
    std::string current = name;
    for (int depth = 0; depth < 64 && !current.empty(); depth++) // 64: a cycle in a broken file stops
    {
        if (const TypeInfo *t = registered(current))
        {
            while (t && !t->construct)
                t = t->base; // an abstract engine type: its nearest constructible base
            return t;
        }
        const GameType *g = find(current);
        if (!g)
            return nullptr;
        current = g->base;
    }
    return nullptr;
}

bool GameTypeTable::hasMember(const std::string &typeName, const std::string &member,
                              std::vector<std::string> GameType::*list) const
{
    std::string current = typeName;
    for (int depth = 0; depth < 64 && !current.empty(); depth++)
    {
        const GameType *g = find(current);
        if (!g)
            return false;
        const std::vector<std::string> &members = g->*list;
        if (std::find(members.begin(), members.end(), member) != members.end())
            return true;
        current = g->base;
    }
    return false;
}

bool GameTypeTable::hasProperty(const std::string &typeName, const std::string &property) const
{
    return hasMember(typeName, property, &GameType::properties);
}

bool GameTypeTable::hasSignal(const std::string &typeName, const std::string &signal) const
{
    return hasMember(typeName, signal, &GameType::signals);
}

bool GameTypeTable::hasMethod(const std::string &typeName, const std::string &method) const
{
    return hasMember(typeName, method, &GameType::methods);
}
