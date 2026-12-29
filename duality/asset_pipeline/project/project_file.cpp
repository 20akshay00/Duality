#include "duality/asset_pipeline/project/project_file.h"

#include "duality/asset_pipeline/project/engine_limits_table.h"
#include "duality/asset_pipeline/project/screen_plan_file.h"

#include "third_party/nlohmann/json.hpp"

#include <algorithm>
#include <cctype>

namespace {

using json = nlohmann::ordered_json;

const std::vector<std::string> KEYS{"name",       "title",           "subtitle", "author",         "startScene",
                                    "startSceneOther", "icon", "console", "lowProcessorMode", "collisionLayers", "meshLayers", "screenPlan",
                                    "vramRecipe", "link", "limits"};

// The lists of layer names, by key: read, checked and written alike.
struct LayerNames
{
    const char *key;
    std::vector<std::string> ProjectFile::*names;
};
const LayerNames LAYER_NAMES[] = {{"collisionLayers", &ProjectFile::collisionLayers},
                                  {"meshLayers", &ProjectFile::meshLayers}};

// A name for files and folders: lower-case letters, digits, '_' and '-'.
bool isFileName(const std::string &s)
{
    return !s.empty() && std::all_of(s.begin(), s.end(), [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
    });
}

// A value for a make assignment: `$` doubled, `#` escaped (else a comment), no newlines.
std::string makeValue(const std::string &s)
{
    std::string out;
    for (char c : s)
    {
        if (c == '$')
            out += "$$";
        else if (c == '#')
            out += "\\#";
        else if (c != '\n' && c != '\r')
            out += c;
    }
    return out;
}

} // namespace

bool readProjectFile(const std::string &text, ProjectFile &out, std::vector<std::string> &errors)
{
    errors.clear();
    json doc;
    try
    {
        doc = json::parse(text, nullptr, true, true); // allow comments
    }
    catch (const json::parse_error &e)
    {
        errors.push_back(std::string("not JSON: ") + e.what());
        return false;
    }
    if (!doc.is_object())
    {
        errors.push_back("expected { \"name\": ..., \"title\": ... }");
        return false;
    }
    out = ProjectFile{};
    for (auto it = doc.begin(); it != doc.end(); ++it)
        if (std::find(KEYS.begin(), KEYS.end(), it.key()) == KEYS.end())
            errors.push_back("unknown key '" + it.key() + "'");

    auto text_ = [&](const char *key, std::string &to, bool required) {
        if (!doc.contains(key))
        {
            if (required)
                errors.push_back(std::string("needs \"") + key + "\"");
            return;
        }
        if (!doc[key].is_string())
        {
            errors.push_back(std::string("\"") + key + "\" must be text in quotes");
            return;
        }
        to = doc[key].get<std::string>();
    };
    text_("name", out.name, true);
    text_("title", out.title, true);
    text_("subtitle", out.subtitle, false);
    text_("author", out.author, false);
    text_("startScene", out.startScene, false);
    text_("startSceneOther", out.startSceneOther, false);
    text_("icon", out.icon, false);
    text_("console", out.console, false);
    text_("link", out.link, false);
    if (doc.contains("lowProcessorMode"))
    {
        if (doc["lowProcessorMode"].is_boolean())
            out.lowProcessorMode = doc["lowProcessorMode"].get<bool>();
        else
            errors.push_back("\"lowProcessorMode\" must be true or false");
    }
    // The values' checks, but not again for a missing name or title (reported above).
    std::vector<std::string> checks;
    checkProjectFile(out, checks);
    for (const std::string &c : checks)
        if (!(out.name.empty() && c.rfind("\"name\"", 0) == 0) &&
            !(!doc.contains("title") && c.rfind("\"title\"", 0) == 0))
            errors.push_back(c);
    if (doc.contains("screenPlan"))
    {
        std::string problem;
        out.hasScreenPlan = parseScreenPlan(doc["screenPlan"], out.screenPlan, problem);
        if (!out.hasScreenPlan)
            errors.push_back(problem);
    }
    if (doc.contains("vramRecipe"))
    {
        std::string problem;
        out.hasVramRecipe = parseVramRecipe(doc["vramRecipe"], out.vramRecipe, problem);
        if (!out.hasVramRecipe)
            errors.push_back(problem);
    }
    // The scenes' default plan must fit both screens with their default recipe.
    if (out.hasScreenPlan || out.hasVramRecipe)
        for (Engine e : {Engine::Main, Engine::Sub})
        {
            const std::string problem = planProblem(toScreenPlan(out.screenPlan), out.vramRecipe, e);
            if (!problem.empty())
                errors.push_back(std::string("\"screenPlan\" with the \"") + vramRecipeLabel(out.vramRecipe) +
                                 "\" recipe, " + (e == Engine::Main ? "top" : "bottom") + " screen: " + problem);
        }
    // Comments before the opening brace, kept for writeProjectFile.
    std::string before = text.substr(0, text.find('{'));
    while (!before.empty() && std::isspace(static_cast<unsigned char>(before.back())))
        before.pop_back();
    out.leadingComment = before.empty() ? "" : before + "\n";

    if (doc.contains("limits"))
    {
        const json &limits = doc["limits"];
        if (!limits.is_object())
            errors.push_back("\"limits\": { \"name\": number, ... } (Project Settings > Engine limits)");
        else
            for (auto it = limits.begin(); it != limits.end(); ++it)
            {
                const EngineLimit *limit = findEngineLimit(it.key());
                if (!limit)
                    errors.push_back("\"limits\": unknown limit '" + it.key() + "'");
                else if (!it.value().is_number_integer())
                    errors.push_back("\"limits\": '" + it.key() + "' must be a whole number");
                else if (const std::string problem = engineLimitProblem(*limit, it.value().get<long long>());
                         !problem.empty())
                    errors.push_back("\"limits\": " + problem);
                else if (it.value().get<int>() != limit->defaultValue)
                    out.limits[it.key()] = it.value().get<int>();
            }
    }
    for (const LayerNames &list : LAYER_NAMES)
        if (doc.contains(list.key))
        {
            const json &layers = doc[list.key];
            const std::string quotedKey = std::string("\"") + list.key + "\"";
            if (!layers.is_array() || layers.size() > size_t(MAX_LAYER_NAMES))
                errors.push_back(quotedKey + ": a list of at most 32 names");
            else
                for (const json &l : layers)
                {
                    if (!l.is_string())
                    {
                        errors.push_back(quotedKey + ": each layer is a name in quotes (\"\" for an unnamed one)");
                        break;
                    }
                    (out.*list.names).push_back(l.get<std::string>());
                }
        }
    return errors.empty();
}

void checkProjectFile(const ProjectFile &p, std::vector<std::string> &errors)
{
    if (!isFileName(p.name))
        errors.push_back("\"name\" '" + p.name + "': lower-case letters, digits, '_' and '-' only (it names files)");
    for (const std::string &part : {p.title, p.subtitle, p.author})
        if (part.find(';') != std::string::npos || part.find('"') != std::string::npos)
            errors.push_back("'" + part + "': no ';' or '\"' (the DS menu's title is \"title;subtitle;author\")");
    for (const LayerNames &list : LAYER_NAMES)
        if ((p.*list.names).size() > size_t(MAX_LAYER_NAMES))
            errors.push_back(std::string("\"") + list.key + "\": a list of at most 32 names");
    if (p.title.empty())
        errors.push_back("\"title\" is empty");
    if (p.console != "DS" && p.console != "DSi")
        errors.push_back("\"console\" '" + p.console + "': \"DS\" (runs on both) or \"DSi\" (DSi only)");
    if (!p.link.empty() && p.link != "receiver")
        errors.push_back("\"link\" '" + p.link + "': \"receiver\" (dlreceive) or left out");
    for (const auto &[key, value] : p.limits)
    {
        const EngineLimit *limit = findEngineLimit(key);
        if (!limit)
            errors.push_back("\"limits\": unknown limit '" + key + "'");
        else if (const std::string problem = engineLimitProblem(*limit, value); !problem.empty())
            errors.push_back(problem);
    }
}

int projectLimit(const ProjectFile &p, const std::string &key)
{
    if (const auto it = p.limits.find(key); it != p.limits.end())
        return it->second;
    const EngineLimit *limit = findEngineLimit(key);
    return limit ? limit->defaultValue : 0;
}

std::string writeProjectFile(const ProjectFile &p)
{
    auto quoted = [](const std::string &s) { return json(s).dump(); };
    std::string out = p.leadingComment + "{\n  \"name\": " + quoted(p.name) + ",\n  \"title\": " + quoted(p.title);
    auto optional = [&](const char *key, const std::string &value) {
        if (!value.empty())
            out += std::string(",\n  \"") + key + "\": " + quoted(value);
    };
    optional("subtitle", p.subtitle);
    optional("author", p.author);
    optional("startScene", p.startScene);
    optional("startSceneOther", p.startSceneOther);
    optional("icon", p.icon);
    if (p.console != "DS")
        optional("console", p.console);
    if (p.lowProcessorMode)
        out += ",\n  \"lowProcessorMode\": true";
    for (const LayerNames &list : LAYER_NAMES)
    {
        std::vector<std::string> layers = p.*list.names;
        while (!layers.empty() && layers.back().empty())
            layers.pop_back();
        if (layers.empty())
            continue;
        out += std::string(",\n  \"") + list.key + "\": ["; // on one line: they read as a list of bits
        for (size_t i = 0; i < layers.size(); ++i)
            out += (i ? ", " : "") + quoted(layers[i]);
        out += "]";
    }
    if (p.hasScreenPlan) // on one line: four short entries
        out += ",\n  \"screenPlan\": " + screenPlanJson(p.screenPlan).dump(-1, ' ', false);
    if (p.hasVramRecipe) // a name, or nine short entries on one line
        out += ",\n  \"vramRecipe\": " + vramRecipeJson(p.vramRecipe).dump(-1, ' ', false);
    optional("link", p.link);
    // In the table's order, one per line; defaults left out.
    std::string limits;
    for (const EngineLimit &l : engineLimits())
        if (const auto it = p.limits.find(l.key); it != p.limits.end() && it->second != l.defaultValue)
            limits += std::string(limits.empty() ? "" : ",") + "\n    " + quoted(l.key) + ": " + std::to_string(it->second);
    if (!limits.empty())
        out += ",\n  \"limits\": {" + limits + "\n  }";
    return out + "\n}\n";
}

std::string projectMakefile(const ProjectFile &p)
{
    std::string out = "# Generated from project.json by dlproject (duality.mk): edit project.json, not this.\n";
    auto line = [&](const char *var, const std::string &value) {
        if (!value.empty())
            out += std::string(var) + " := " + makeValue(value) + "\n";
    };
    line("NAME", p.name);
    line("GAME_TITLE", p.title);
    line("GAME_SUBTITLE", p.subtitle);
    line("GAME_AUTHOR", p.author);
    line("START_SCENE", p.startScene);
    line("START_SCENE_OTHER", p.startSceneOther);
    line("GAME_ICON", p.icon);
    line("CONSOLE", p.console);
    line("LOW_PROCESSOR_MODE", p.lowProcessorMode ? "1" : "");
    line("LINK", p.link);
    // The engine limits as compiler flags (duality.mk adds them to DEFINES): engine objects built with
    // them are kept apart, and the game's own objects are rebuilt when they change.
    std::string defines;
    for (const EngineLimit &l : engineLimits())
        if (const auto it = p.limits.find(l.key); it != p.limits.end() && it->second != l.defaultValue)
            defines += std::string(defines.empty() ? "" : " ") + "-D" + l.macro + "=" + std::to_string(it->second);
    line("LIMIT_DEFINES", defines);
    return out;
}
