#include "duality/asset_pipeline/scenes/scene_converter.h"

#include "duality/asset_pipeline/art/art_converter.h" // setMarkupColors
#include "duality/asset_pipeline/fonts/latin1_text.h"
#include "duality/asset_pipeline/fonts/markup_baker.h"
#include "duality/asset_pipeline/project/color_text.h"
#include "duality/asset_pipeline/project/project_file.h"
#include "duality/asset_pipeline/project/screen_plan_file.h"
#include "duality/asset_pipeline/scenes/game_type_table.h"
#include "duality/asset_pipeline/scenes/scene_writer.h"
#include "duality/asset_pipeline/strings/string_table_builder.h"
#include "duality/audio/audio.h"
#include "duality/core/math/geometry/collision_mesh.h"
#include "duality/core/memory/engine_limits.h" // DL_MARKUP_COLORS_DEFAULT
#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/2d/text/rich_text_label.h"
#include "duality/nodes/io/scene_data.h"
#include "duality/nodes/object/node.h"
#include "duality/nodes/object/registry.h"
#include "duality/render/2d/tile_map_data.h"
#include "duality/render/3d/mesh.h"
#include "duality/render/3d/standard_material_3d.h"
#include "duality/render/text/font.h"
#include "duality/render/textures/texture.h"

#include "third_party/nlohmann/json.hpp"

#include <algorithm>
#include <sstream>
#include <fstream>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <map>
#include <tuple>
#include <cctype>
#include <cstdint>

// A RichTextLabel's text, whose markup is baked (asset_pipeline/fonts/markup_baker.h).
static bool isMarkupText(const TypeInfo &type, const Property &p)
{
    return type.inherits(RichTextLabel::TYPE) && std::strcmp(p.name, "text") == 0;
}

// A Label's text, which may be a key of strings.csv (setStringKeys).
static bool isLabelText(const TypeInfo &type, const Property &p)
{
    return type.inherits(Label::TYPE) && std::strcmp(p.name, "text") == 0;
}

// The game's string keys, sorted (setStringKeys); empty: the game has no strings.csv.
static std::vector<std::string> stringKeys;

void setStringKeys(std::vector<std::string> keys)
{
    std::sort(keys.begin(), keys.end());
    stringKeys = std::move(keys);
}

// ordered_json keeps keys in the order they were written (the default json
// sorts them), so files written back out by tools stay readable.
using json = nlohmann::ordered_json;

namespace {

// --- Spelling suggestions --------------------------------------------------------------

int editDistance(const std::string &a, const std::string &b)
{
    std::vector<int> row(b.size() + 1);
    for (size_t j = 0; j <= b.size(); j++)
        row[j] = int(j);
    for (size_t i = 1; i <= a.size(); i++)
    {
        int diagonal = row[0];
        row[0] = int(i);
        for (size_t j = 1; j <= b.size(); j++)
        {
            int above = row[j];
            bool same = std::tolower(a[i - 1]) == std::tolower(b[j - 1]);
            row[j] = std::min({row[j] + 1, row[j - 1] + 1, diagonal + (same ? 0 : 1)});
            diagonal = above;
        }
    }
    return row[b.size()];
}

std::string suggest(const std::string &word, const std::vector<std::string> &options)
{
    const std::string *best = nullptr;
    int bestDistance = 1 << 30;
    for (const std::string &o : options)
    {
        int d = editDistance(word, o);
        if (d < bestDistance)
        {
            bestDistance = d;
            best = &o;
        }
    }
    if (best && bestDistance <= 3 && bestDistance < int(word.size()))
        return " (did you mean '" + *best + "'?)";
    if (!options.empty() && options.size() <= 12)
    {
        std::string list;
        for (const std::string &o : options)
            list += (list.empty() ? "" : ", ") + o;
        return " (known: " + list + ")";
    }
    return "";
}

std::vector<std::string> typeNames()
{
    std::vector<std::string> names;
    for (const registry::Registrar *r = registry::first(); r; r = r->next)
        if (r->type->construct)
            names.push_back(r->type->name);
    std::sort(names.begin(), names.end());
    return names;
}

std::vector<std::string> propertyNames(const TypeInfo &type)
{
    std::vector<std::string> names;
    for (const TypeInfo *t = &type; t; t = t->base)
        for (int i = 0; i < t->propertyCount; i++)
            names.push_back(t->properties[i].name);
    return names;
}

std::vector<std::string> signalNames(const TypeInfo &type)
{
    std::vector<std::string> names;
    for (const TypeInfo *t = &type; t; t = t->base)
        for (int i = 0; i < t->signalCount; i++)
            names.push_back(t->signals[i].name);
    return names;
}

std::vector<std::string> methodNames(const TypeInfo &type)
{
    std::vector<std::string> names;
    for (const TypeInfo *t = &type; t; t = t->base)
        for (int i = 0; i < t->methodCount; i++)
            names.push_back(t->methods[i].name);
    return names;
}

// "(Fruit&)" from the compiler's spelling of signatureName<Args...>:
// GCC "... [with Args = {Fruit&}]", Clang "... [Args = <Fruit &>]".
std::string argumentsText(const SignatureInfo &signature)
{
    // GCC writes "[with Args = {Fruit&, int}]", Clang "[Args = <Fruit &, int>]".
    const std::string f = signature.name();
    const size_t start = f.find("Args = ");
    const size_t end = f.rfind(']');
    if (start == std::string::npos || end == std::string::npos || end < start + 9)
        return "(?)";
    const std::string list = f.substr(start + 8, end - start - 9);
    std::string text;
    for (size_t i = 0; i < list.size(); i++)
        if (!(list[i] == ' ' && i + 1 < list.size() && (list[i + 1] == '&' || list[i + 1] == '*')))
            text += list[i];
    return "(" + text + ")";
}

std::vector<std::string> textureNames()
{
    std::vector<std::string> names;
    for (const Texture *t = Texture::first(); t; t = t->next())
        names.push_back(t->name());
    std::sort(names.begin(), names.end());
    return names;
}

std::vector<std::string> meshNames()
{
    std::vector<std::string> names;
    for (int i = 0; i < Mesh::count(); i++)
        names.push_back(Mesh::at(i).name);
    return names;
}

std::vector<std::string> collisionMeshNames()
{
    std::vector<std::string> names;
    for (int i = 0; i < CollisionMesh::count(); i++)
        names.push_back(CollisionMesh::at(i).name);
    return names;
}

// The materials registered now (the game's compiled ones, or RuntimeMaterials').
std::vector<std::string> materialNames()
{
    std::vector<std::string> names;
    for (const MaterialEntry *e = MaterialEntry::first(); e; e = e->next())
        names.push_back(e->name());
    std::sort(names.begin(), names.end());
    return names;
}

std::vector<std::string> compiledFontNames()
{
    std::vector<std::string> names;
    for (const Font *f = Font::first(); f; f = f->next())
        names.push_back(f->name());
    std::sort(names.begin(), names.end());
    return names;
}

std::vector<std::string> compiledSoundNames()
{
    std::vector<std::string> names;
    if (const SoundBankData *bank = audio::bank())
        for (int i = 0; i < bank->count; i++)
            names.push_back(bank->entries[i].name);
    std::sort(names.begin(), names.end());
    return names;
}

std::vector<std::string> split(const std::string &path)
{
    std::vector<std::string> parts;
    size_t start = 0;
    while (start <= path.size())
    {
        size_t end = path.find('/', start);
        if (end == std::string::npos)
            end = path.size();
        parts.push_back(path.substr(start, end - start));
        start = end + 1;
    }
    return parts;
}

// --- The conversion ----------------------------------------------------------------------

constexpr double FX12_LIMIT = 524288.0; // 2^19: fx12 is 20.12, so |value| < 2^19

struct PathRef
{
    std::string owner; // absolute path of the node holding the NodeRef ("" = root)
    std::string path;  // as written, relative to the owner
    std::string where; // for messages
};

class Converter
{
public:
    Converter(const std::vector<std::string> &sceneNames, const std::vector<std::string> &fontNames,
              const std::vector<std::string> &artNames, const std::vector<std::string> &soundNames,
              const std::vector<std::string> &mapNames, const SceneSource &sources,
              const GameTypeTable *gameTypes = nullptr)
        : sceneNames_(sceneNames), fontNames_(fontNames.empty() ? compiledFontNames() : fontNames),
          artNames_(artNames), soundNames_(soundNames.empty() ? compiledSoundNames() : soundNames),
          mapNames_(mapNames), sources_(sources), gameTypes_(gameTypes)
    {
    }

    ConvertResult run(const std::string &text)
    {
        json doc;
        try
        {
            doc = json::parse(text, nullptr, true, /*ignore_comments=*/true);
        }
        catch (const json::parse_error &e)
        {
            // e.what() is "[json.exception.parse_error.101] parse error at line 3, column 5: ..."
            std::string what = e.what();
            size_t at = what.find("] ");
            error("(file)", "JSON " + (at == std::string::npos ? what : what.substr(at + 2)));
            return finish();
        }

        if (!doc.is_object() || !doc.contains("nodes") || !doc["nodes"].is_array() || doc["nodes"].empty())
        {
            error("(file)", "expected { \"nodes\": [ ... ] } with at least one node (the root)");
            return finish();
        }

        static const std::vector<std::string> KEYS{"layout",     "screen", "screenPlan", "vramRecipe",
                                                   "nodes",      "connections"};
        for (auto it = doc.begin(); it != doc.end(); ++it)
            if (std::find(KEYS.begin(), KEYS.end(), it.key()) == KEYS.end())
                error("(file)", "unknown key '" + it.key() + "'" + suggest(it.key(), KEYS));
        readSettings(doc);

        std::vector<std::string> expanding; // the scenes being expanded, outermost first
        expandInstances(doc, expanding, "");
        if (!result_.ok())
            return finish(); // the instances' nodes are missing: the rest would only cascade

        int index = 0;
        for (const json &node : doc["nodes"])
            addNode(node, index++);
        checkPaths();

        if (doc.contains("connections"))
        {
            if (!doc["connections"].is_array())
                error("(file)", "\"connections\" must be a list");
            else
            {
                index = 0;
                for (const json &c : doc["connections"])
                    addConnection(c, index++);
            }
        }
        return finish();
    }

private:
    void error(const std::string &where, const std::string &message) { result_.errors.push_back(where + ": " + message); }

    // "layout": "Dual" (the default) or "Single"; "screen": "Top" (the default) or
    // "Bottom", a Single scene's screen when the code loading it doesn't say.
    void readSettings(const json &doc)
    {
        SceneSettings settings;
        auto choice = [&](const char *key, const std::vector<std::string> &options) -> int {
            if (!doc.contains(key))
                return 0;
            const json &v = doc[key];
            for (size_t i = 0; v.is_string() && i < options.size(); i++)
                if (v.get<std::string>() == options[i])
                    return int(i);
            error("(file)", std::string("\"") + key + "\" must be \"" + options[0] + "\" or \"" + options[1] + "\"" +
                                (v.is_string() ? suggest(v.get<std::string>(), options) : std::string()));
            return 0;
        };
        settings.layout = choice("layout", {"Dual", "Single"}) == 1 ? SceneLayout::Single : SceneLayout::Dual;
        settings.screen = choice("screen", {"Top", "Bottom"}) == 1 ? Screen::Bottom : Screen::Top;
        if (doc.contains("screen") && settings.layout != SceneLayout::Single)
            error("(file)", "\"screen\" is for a scene with \"layout\": \"Single\" (a Dual scene has both)");
        // Its screens' plan: its own, or the project's (setProjectScreenPlan).
        settings.plan = projectScreenPlan();
        if (doc.contains("screenPlan"))
        {
            ScreenPlanSpec spec;
            std::string problem;
            if (parseScreenPlan(doc["screenPlan"], spec, problem))
                settings.plan = toScreenPlan(spec);
            else
                error("(file)", problem);
        }
        // Its VRAM recipe: its own, or the project's (setProjectVramRecipe).
        settings.recipe = projectVramRecipe();
        if (doc.contains("vramRecipe"))
        {
            std::string problem;
            if (!parseVramRecipe(doc["vramRecipe"], settings.recipe, problem))
                error("(file)", problem);
        }
        // The plan must fit its screens with that recipe (a Single scene's as its file's screen is
        // driven by default: top by the main engine). On the DS the main engine's scene decides the
        // recipe, so a Single scene on the sub engine is checked again when it loads.
        for (Engine e : {Engine::Main, Engine::Sub})
        {
            const bool shown = settings.layout == SceneLayout::Dual ||
                               (settings.screen == Screen::Top) == (e == Engine::Main);
            const std::string problem = shown ? planProblem(settings.plan, settings.recipe, e) : "";
            if (!problem.empty())
                error("(file)", std::string("the screen plan with the \"") + vramRecipeLabel(settings.recipe) +
                                    "\" VRAM recipe, " + (e == Engine::Main ? "top" : "bottom") + " screen: " +
                                    problem);
        }
        writer_.setSettings(settings);
    }

    // --- Instances: replaced by the instanced scenes' nodes, before anything else ---------

    // A node's path in its own scene, from its "name" and "parent" ("" for the root).
    static std::string pathOf(const json &n, bool root)
    {
        if (root)
            return "";
        const std::string parent = n.contains("parent") && n["parent"].is_string() ? n["parent"].get<std::string>() : ".";
        const std::string name = n.contains("name") && n["name"].is_string() ? n["name"].get<std::string>() : "";
        return parent == "." ? name : parent + "/" + name;
    }

    // A path from an instanced scene's root, as a path from the outer scene's root,
    // the instance being at `instancePath` ("" = the instance is the outer root).
    static std::string pathInInstance(const std::string &instancePath, const std::string &path)
    {
        if (path == "." || path.empty())
            return instancePath.empty() ? "." : instancePath;
        return instancePath.empty() ? path : instancePath + "/" + path;
    }

    // Is the type called `type` `base` or derived from it? The game's types first (editor
    // mode: the table from registry.json), then this program's registry.
    bool derivesFrom(std::string type, const std::string &base) const
    {
        for (int guard = 0; guard < 64; ++guard)
        {
            if (type == base)
                return true;
            if (const GameType *g = gameTypes_ ? gameTypes_->find(type) : nullptr)
            {
                type = g->base.empty() ? "Node" : g->base;
                continue;
            }
            const TypeInfo *t = registry::find(type.c_str());
            const TypeInfo *b = registry::find(base.c_str());
            return t && b && std::strcmp(t->name, type.c_str()) == 0 && t->inherits(*b);
        }
        return false;
    }

    // Replace every instance node in doc["nodes"] by the instanced scene's nodes
    // (themselves expanded first). `expanding`: the scenes being expanded, to catch a
    // scene inside itself. `scene`: this document's scene name, for messages ("" = the
    // file being converted). Errors go to the result; a broken instance is left out
    // (nodes under it then report a missing parent).
    void expandInstances(json &doc, std::vector<std::string> &expanding, const std::string &scene)
    {
        if (!doc.contains("nodes") || !doc["nodes"].is_array())
            return;
        bool any = false;
        for (const json &n : doc["nodes"])
            any = any || (n.is_object() && (n.contains("instance") || n.contains("overrides")));
        if (!any)
            return;

        json nodes = json::array(), connections = json::array();
        const std::string prefix = scene.empty() ? "" : "(in " + scene + ") ";
        for (size_t i = 0; i < doc["nodes"].size(); i++)
        {
            const json &n = doc["nodes"][i];
            const std::string at = n.is_object() ? pathOf(n, i == 0) : "";
            const std::string where =
                prefix + (n.is_object() && n.contains("name") && n["name"].is_string()
                              ? (at.empty() ? n["name"].get<std::string>() : at)
                              : "nodes[" + std::to_string(i) + "]");
            if (!n.is_object() || !n.contains("instance"))
            {
                if (n.is_object() && n.contains("overrides"))
                    error(where, "\"overrides\" belongs to instances (nodes with \"instance\")");
                nodes.push_back(n);
                continue;
            }
            if (!n["instance"].is_string() || n["instance"].get<std::string>().empty())
            {
                error(where, "\"instance\" names a scene, like \"coin\"");
                continue;
            }
            const std::string name = n["instance"];
            if (!n.contains("name") || !n["name"].is_string() || n["name"].get<std::string>().empty())
            {
                error(where, "needs a \"name\"");
                continue;
            }
            if (std::find(expanding.begin(), expanding.end(), name) != expanding.end())
            {
                std::string chain;
                for (const std::string &s : expanding)
                    chain += s + " -> ";
                error(where, "scene '" + name + "' would contain itself (" + chain + name + ")");
                continue;
            }
            std::optional<std::string> text = sources_ ? sources_(name) : std::nullopt;
            if (!text)
            {
                error(where, sources_ ? "unknown scene '" + name + "' (scenes are scenes/NAME.scene.json, and maps)" +
                                            suggest(name, sceneNames_)
                                      : std::string("instances aren't available here"));
                continue;
            }
            json inner;
            try
            {
                inner = json::parse(*text, nullptr, true, /*ignore_comments=*/true);
            }
            catch (const json::parse_error &)
            {
                error(where, "scene '" + name + "' isn't valid JSON (see its own errors)");
                continue;
            }
            if (!inner.is_object() || !inner.contains("nodes") || !inner["nodes"].is_array() ||
                inner["nodes"].empty() || !inner["nodes"][0].is_object())
            {
                error(where, "scene '" + name + "' has no nodes (see its own errors)");
                continue;
            }
            expanding.push_back(name);
            const size_t errorsBefore = result_.errors.size();
            expandInstances(inner, expanding, name);
            expanding.pop_back();
            if (result_.errors.size() > errorsBefore)
                continue;

            // "editable": the editor lists the instance's insides (Godot's "Editable
            // children"); nothing for the game.
            if (n.contains("editable") && !n["editable"].is_boolean())
                error(where, "\"editable\" is true or false");
            for (const char *flag : {"locked", "grouped"}) // the canvas's (as on any node)
                if (n.contains(flag) && !n[flag].is_boolean())
                    error(where, std::string("\"") + flag + "\" is true or false");

            // The instance's root: this node's name and place, the scene's type and
            // properties, this node's properties over them.
            json root = inner["nodes"][0];
            root["name"] = n["name"];
            // "type": a script on the instance (Godot's), a type derived from its root's.
            if (n.contains("type"))
            {
                const std::string base = root.contains("type") && root["type"].is_string() ? root["type"].get<std::string>() : "";
                if (!n["type"].is_string() || n["type"].get<std::string>().empty())
                    error(where, "\"type\" names a type, like \"Coin\"");
                else if (!base.empty() && !derivesFrom(n["type"], base))
                    error(where, "type '" + n["type"].get<std::string>() + "' doesn't derive from " + base +
                                     ", the root type of scene '" + name + "'");
                else
                    root["type"] = n["type"];
            }
            if (n.contains("parent"))
                root["parent"] = n["parent"];
            else
                root.erase("parent");
            // "groups": the instance's own, after its scene root's (addNode checks them).
            if (n.contains("groups"))
            {
                if (!root.contains("groups") || !root["groups"].is_array() || !n["groups"].is_array())
                    root["groups"] = n["groups"];
                else
                    for (const json &g : n["groups"])
                        if (std::find(root["groups"].begin(), root["groups"].end(), g) == root["groups"].end())
                            root["groups"].push_back(g);
            }
            if (n.contains("props"))
            {
                if (!n["props"].is_object())
                    error(where, "\"props\" must be an object");
                else
                    for (auto it = n["props"].begin(); it != n["props"].end(); ++it)
                        root["props"][it.key()] = it.value();
            }

            // The scene's other nodes, under it; "overrides" set properties on them.
            json rest = json::array();
            std::map<std::string, size_t> byPath; // path in the scene -> index in rest
            for (size_t k = 1; k < inner["nodes"].size(); k++)
            {
                json m = inner["nodes"][k];
                if (!m.is_object())
                    continue;
                byPath[pathOf(m, false)] = rest.size();
                m["parent"] = pathInInstance(at, m.contains("parent") && m["parent"].is_string()
                                            ? m["parent"].get<std::string>()
                                            : std::string("."));
                rest.push_back(std::move(m));
            }
            if (n.contains("overrides"))
            {
                if (!n["overrides"].is_object())
                    error(where, "\"overrides\" is { \"path in the scene\": { properties } }");
                else
                    for (auto it = n["overrides"].begin(); it != n["overrides"].end(); ++it)
                    {
                        auto found = byPath.find(it.key());
                        if (found == byPath.end())
                        {
                            std::vector<std::string> known;
                            for (const auto &entry : byPath)
                                known.push_back(entry.first);
                            error(where, "overrides: scene '" + name + "' has no node '" + it.key() + "'" +
                                             suggest(it.key(), known));
                        }
                        else if (!it.value().is_object())
                            error(where, "overrides: '" + it.key() + "' must be { properties }");
                        else
                            for (auto p = it.value().begin(); p != it.value().end(); ++p)
                                rest[found->second]["props"][p.key()] = p.value();
                    }
            }
            nodes.push_back(std::move(root));
            for (json &m : rest)
                nodes.push_back(std::move(m));
            if (inner.contains("connections") && inner["connections"].is_array())
                for (json c : inner["connections"])
                {
                    if (!c.is_object())
                        continue;
                    for (const char *end : {"from", "to"})
                        if (c.contains(end) && c[end].is_string())
                            c[end] = pathInInstance(at, c[end].get<std::string>());
                    connections.push_back(std::move(c));
                }
        }
        doc["nodes"] = std::move(nodes);
        if (doc.contains("connections") && doc["connections"].is_array())
            for (const json &c : doc["connections"])
                connections.push_back(c);
        if (!connections.empty())
            doc["connections"] = std::move(connections);
    }

    // Editor mode: the scene is written whatever was wrong (what was wrong is
    // left out), as long as it has its root.
    ConvertResult finish()
    {
        if (result_.ok() || (gameTypes_ && writer_.nodeCount() > 0))
            result_.bytes = writer_.bytes();
        return std::move(result_);
    }

    void addNode(const json &n, int index)
    {
        std::string label = "nodes[" + std::to_string(index) + "]";
        if (!n.is_object())
        {
            error(label, "a node must be an object { \"name\", \"type\", \"parent\", \"props\" }");
            return;
        }
        static const std::vector<std::string> KEYS{"name", "type", "parent", "props", "groups", "locked", "grouped"};
        for (auto it = n.begin(); it != n.end(); ++it)
            if (std::find(KEYS.begin(), KEYS.end(), it.key()) == KEYS.end())
                error(label, "unknown key '" + it.key() + "'" + suggest(it.key(), KEYS));
        // "locked", "grouped": how the editor's canvas treats the node; nothing for the game.
        for (const char *flag : {"locked", "grouped"})
            if (n.contains(flag) && !n[flag].is_boolean())
                error(label, std::string("\"") + flag + "\" is true or false");

        if (!n.contains("name") || !n["name"].is_string() || n["name"].get<std::string>().empty())
        {
            error(label, "needs a \"name\"");
            return;
        }
        std::string name = n["name"];
        if (name == "." || name == ".." || name.find('/') != std::string::npos)
        {
            error(label, "'" + name + "' can't be a name ('.', '..' and '/' are path syntax)");
            return;
        }

        // Where does it go?
        int parent = -1;
        std::string path; // absolute, from the root; "" is the root itself
        if (index == 0)
        {
            if (n.contains("parent"))
                error(name, "the first node is the root and has no \"parent\"");
        }
        else
        {
            if (!n.contains("parent") || !n["parent"].is_string())
            {
                error(name, "needs a \"parent\": \".\" for the root, or a path like \"Sun/Ring\"");
                return;
            }
            std::string parentPath = n["parent"];
            if (parentPath == ".")
                parentPath = "";
            auto found = paths_.find(parentPath);
            if (found == paths_.end())
            {
                std::vector<std::string> known;
                for (auto &[p, i] : paths_)
                    if (!p.empty())
                        known.push_back(p);
                error(name, "parent '" + n["parent"].get<std::string>() + "' doesn't exist (or comes later "
                            "in the list; parents must come first)" + suggest(n["parent"], known));
                return;
            }
            if (found->second < 0)
                return; // the parent was already reported as broken: don't cascade
            parent = found->second;
            path = parentPath.empty() ? name : parentPath + "/" + name;
            if (paths_.count(path))
            {
                error(path, "two nodes have this path (sibling names must differ)");
                return;
            }
        }
        std::string where = index == 0 ? name : path;

        // What is it?
        const TypeInfo *type = nullptr;
        bool unknownType = false; // editor mode: shown as a Node2D, its properties left out
        if (n.contains("type") && n["type"].is_string())
        {
            std::string typeName = n["type"];
            type = registry::find(typeName.c_str());
            if (type && std::strcmp(type->name, typeName.c_str()) != 0)
                type = nullptr; // a hash collision with another name: treat as unknown
            if (!type && gameTypes_ && gameTypes_->find(typeName))
            {
                // Editor mode: a game type, shown as the nearest type this program has.
                type = gameTypes_->constructibleBase(typeName);
                if (type)
                    gameTypeAt_[path] = typeName;
                else
                    error(where, "game type '" + typeName + "' has no engine type among its bases");
            }
            else if (!type && gameTypes_)
            {
                error(where, "unknown type '" + typeName + "' (shown as a Node2D, without its properties)" +
                                 suggest(typeName, typeNames()));
                type = registry::find("Node2D");
                unknownType = true;
            }
            else if (!type)
                error(where, "unknown type '" + typeName + "'" + suggest(typeName, typeNames()));
            else if (!type->construct)
            {
                error(where, "type '" + typeName + "' can't be constructed from a scene");
                type = nullptr;
            }
        }
        else
            error(where, "needs a \"type\"");
        if (!type)
        {
            paths_[path] = -1; // known but broken: its children are skipped silently
            return;
        }

        int node = writer_.addNode(type->name, name.c_str(), parent);
        paths_[path] = node;
        types_[path] = type;
        addGroups(n, node, where);

        if (!n.contains("props") || unknownType)
            return;
        if (!n["props"].is_object())
        {
            error(where, "\"props\" must be an object");
            return;
        }
        for (auto it = n["props"].begin(); it != n["props"].end(); ++it)
        {
            const std::string &key = it.key();
            const Property *p = type->findProperty(key.c_str());
            const bool gameProperty = (!p || key != p->name) && gameTypeAt_.count(path) &&
                                      gameTypes_->hasProperty(gameTypeAt_[path], key);
            if (gameProperty)
                continue; // editor mode: the game type's own property, kept in the file, not shown
            if (!p || key != p->name)
                error(where, std::string(type->name) + " has no property '" + key + "'" +
                                 suggest(key, propertyNames(*type)));
            else
                setProperty(node, path, where, *p, it.value(), isMarkupText(*type, *p), isLabelText(*type, *p));
        }
    }

    void setProperty(int node, const std::string &path, const std::string &where, const Property &p, const json &v,
                     bool markup = false, bool labelText = false)
    {
        std::string at = where + "." + p.name;
        auto bad = [&](const std::string &expected) { error(at, "expected " + expected + ", got " + v.dump()); };
        auto fits = [](double d) { return std::fabs(d) < FX12_LIMIT; };

        switch (p.type)
        {
        case PropType::Int:
            if (!v.is_number_integer() || v.get<int64_t>() < INT32_MIN || v.get<int64_t>() > INT32_MAX)
                return bad("a whole number");
            writer_.setInt(node, p.name, int32_t(v.get<int64_t>()));
            return;
        case PropType::Bool:
            if (!v.is_boolean())
                return bad("true or false");
            writer_.setBool(node, p.name, v.get<bool>());
            return;
        case PropType::Fx12:
            if (!v.is_number() || !fits(v.get<double>()))
                return bad("a number below 524288 in size");
            writer_.setFx12(node, p.name, fx12::fromRaw(int32_t(std::llround(v.get<double>() * 4096))));
            return;
        case PropType::Vector2:
            if (!v.is_array() || v.size() != 2 || !v[0].is_number() || !v[1].is_number() ||
                !fits(v[0].get<double>()) || !fits(v[1].get<double>()))
                return bad("[x, y]");
            {
                Vector2 value;
                value.x = fx12::fromRaw(int32_t(std::llround(v[0].get<double>() * 4096)));
                value.y = fx12::fromRaw(int32_t(std::llround(v[1].get<double>() * 4096)));
                writer_.setVec2(node, p.name, value);
            }
            return;
        case PropType::Angle:
            if (!v.is_number())
                return bad("an angle in degrees");
            // Degrees -> binary radians, wrapped to one turn (32768 = 360 degrees).
            writer_.setAngle(node, p.name, int32_t(std::llround(v.get<double>() * 32768.0 / 360.0)) & 0x7FFF);
            return;
        case PropType::Enum:
        {
            std::vector<std::string> names;
            for (int i = 0; i < p.enumInfo->count; i++)
                names.push_back(p.enumInfo->values[i].name);
            const EnumValue *e = v.is_string() ? p.enumInfo->find(v.get<std::string>().c_str()) : nullptr;
            if (!e)
                return error(at, v.dump() + " is not a " + p.enumInfo->name +
                                     (v.is_string() ? suggest(v.get<std::string>(), names) : ""));
            writer_.setEnum(node, p.name, e->value);
            return;
        }
        case PropType::Texture:
        {
            // A texture compiled into this program (procedural, in the game's code), or
            // one of the game's imported textures (art/, compiled into the game itself).
            const std::string name = v.is_string() ? v.get<std::string>() : "";
            const Texture *t = v.is_string() ? Texture::find(name.c_str()) : nullptr;
            const bool known = (t && name == t->name()) ||
                               std::find(artNames_.begin(), artNames_.end(), name) != artNames_.end();
            if (!known)
            {
                std::vector<std::string> all = textureNames();
                all.insert(all.end(), artNames_.begin(), artNames_.end());
                return error(at, "unknown texture " + v.dump() + (v.is_string() ? suggest(name, all) : ""));
            }
            writer_.setTexture(node, p.name, name.c_str());
            return;
        }
        case PropType::NodePath:
            if (!v.is_string() || v.get<std::string>().empty())
                return bad("a path to a node, like \"gun/barrel\" or \"../sun\"");
            pathRefs_.push_back({path, v.get<std::string>(), at});
            if (!gameTypes_) // editor mode: checked, not set (no game code runs to use it)
                writer_.setNodePath(node, p.name, v.get<std::string>().c_str());
            return;
        case PropType::Scene:
        {
            bool known = v.is_string() && (sceneNames_.empty() || std::find(sceneNames_.begin(), sceneNames_.end(),
                                                                            v.get<std::string>()) != sceneNames_.end());
            if (!known)
                return error(at, "unknown scene " + v.dump() + " (scenes are scenes/NAME.scene.json)" +
                                     (v.is_string() ? suggest(v.get<std::string>(), sceneNames_) : ""));
            if (!gameTypes_) // editor mode: checked, not set (only game code uses it; the editor registers no scenes)
                writer_.setScene(node, p.name, v.get<std::string>().c_str());
            return;
        }
        case PropType::String:
        {
            if (!v.is_string() || v.get<std::string>().find('\0') != std::string::npos)
                return bad("text in quotes");
            std::string text = v.get<std::string>(), problem;
            // A Label's text shaped like a key must be one (a typo would show the key on screen).
            if (labelText && !stringKeys.empty() && looksLikeStringKey(text) &&
                !std::binary_search(stringKeys.begin(), stringKeys.end(), text))
                return error(at, "\"" + text + "\" looks like a key, but strings.csv has no such key" +
                                     suggest(text, stringKeys));
            // The fonts' encoding first, one byte per character (latin1_text.h), then the markup: its
            // codes' arguments may be any byte, so baked text isn't UTF-8.
            std::string latin1;
            if (!latin1FromUtf8(text, latin1, problem))
                return error(at, problem);
            if (markup) // a RichTextLabel's text: its tags baked into codes
            {
                std::string baked;
                if (!bakeMarkup(latin1, baked, problem))
                    return error(at, problem);
                latin1 = baked;
            }
            writer_.setString(node, p.name, latin1.c_str());
            return;
        }
        case PropType::Color:
        {
            Color color;
            if (!v.is_string() || !parseColor(v.get<std::string>(), color))
                return bad("a colour like \"#ffcc00\" (or \"#ffcc0080\": half see-through)");
            writer_.setColor(node, p.name, color);
            return;
        }
        case PropType::Font:
        {
            bool known = v.is_string() &&
                         std::find(fontNames_.begin(), fontNames_.end(), v.get<std::string>()) != fontNames_.end();
            if (!known)
                return error(at, "unknown font " + v.dump() + " (fonts are fonts/NAME.font.json)" +
                                     (v.is_string() ? suggest(v.get<std::string>(), fontNames_) : ""));
            writer_.setFont(node, p.name, v.get<std::string>().c_str());
            return;
        }
        case PropType::Sound:
        {
            bool known = v.is_string() &&
                         std::find(soundNames_.begin(), soundNames_.end(), v.get<std::string>()) != soundNames_.end();
            if (!known)
                return error(at, "unknown sound " + v.dump() + " (sounds are files under sounds/, named by their path "
                                 "without the extension)" +
                                     (v.is_string() ? suggest(v.get<std::string>(), soundNames_) : ""));
            if (!gameTypes_) // editor mode: checked, not set (the editor plays no sound)
                writer_.setSound(node, p.name, v.get<std::string>().c_str());
            return;
        }
        case PropType::TileMap:
        {
            const std::string name = v.is_string() ? v.get<std::string>() : "";
            const bool known = (v.is_string() && TileMapData::find(name.c_str())) ||
                               std::find(mapNames_.begin(), mapNames_.end(), name) != mapNames_.end();
            if (!known)
                return error(at, "unknown tile map " + v.dump() + " (map layers are named \"MAP/LAYER\", from maps/)" +
                                     (v.is_string() ? suggest(name, mapNames_) : ""));
            writer_.setTileMap(node, p.name, name.c_str());
            return;
        }
        case PropType::PointList:
        {
            const std::string expected = "a list of points [[x, y], ...] (at most " +
                                         std::to_string(MAX_PROPERTY_POINTS) + ")";
            if (!v.is_array() || v.size() > size_t(MAX_PROPERTY_POINTS))
                return bad(expected.c_str());
            std::vector<Vector2> points;
            for (const json &point : v)
            {
                if (!point.is_array() || point.size() != 2 || !point[0].is_number() || !point[1].is_number() ||
                    !fits(point[0].get<double>()) || !fits(point[1].get<double>()))
                    return bad(expected.c_str());
                points.push_back({fx12::fromRaw(int32_t(std::llround(point[0].get<double>() * 4096))),
                                  fx12::fromRaw(int32_t(std::llround(point[1].get<double>() * 4096)))});
            }
            writer_.setPoints(node, p.name, points);
            return;
        }
        case PropType::Point3List:
        {
            const std::string expected = "a list of 3D points [[x, y, z], ...] (at most " +
                                         std::to_string(MAX_PROPERTY_POINTS_3D) + ")";
            if (!v.is_array() || v.size() > size_t(MAX_PROPERTY_POINTS_3D))
                return bad(expected.c_str());
            std::vector<Vector3> points;
            for (const json &point : v)
            {
                if (!point.is_array() || point.size() != 3)
                    return bad(expected.c_str());
                Vector3 value;
                fx12 *axes[3] = {&value.x, &value.y, &value.z};
                for (int a = 0; a < 3; a++)
                {
                    if (!point[a].is_number() || !fits(point[a].get<double>()))
                        return bad(expected.c_str());
                    *axes[a] = fx12::fromRaw(int32_t(std::llround(point[a].get<double>() * 4096)));
                }
                points.push_back(value);
            }
            writer_.setPoints3(node, p.name, points);
            return;
        }
        case PropType::Vector3:
            if (!v.is_array() || v.size() != 3 || !v[0].is_number() || !v[1].is_number() || !v[2].is_number() ||
                !fits(v[0].get<double>()) || !fits(v[1].get<double>()) || !fits(v[2].get<double>()))
                return bad("[x, y, z]");
            {
                Vector3 value;
                value.x = fx12::fromRaw(int32_t(std::llround(v[0].get<double>() * 4096)));
                value.y = fx12::fromRaw(int32_t(std::llround(v[1].get<double>() * 4096)));
                value.z = fx12::fromRaw(int32_t(std::llround(v[2].get<double>() * 4096)));
                writer_.setVec3(node, p.name, value);
            }
            return;
        case PropType::EulerAngles:
            if (!v.is_array() || v.size() != 3 || !v[0].is_number() || !v[1].is_number() || !v[2].is_number())
                return bad("angles in degrees [x, y, z]");
            {
                // Degrees -> binary radians, each wrapped to one turn (32768 = 360 degrees).
                auto binary = [](double degrees) { return int(std::llround(degrees * 32768.0 / 360.0)) & 0x7FFF; };
                writer_.setEuler(node, p.name,
                                 EulerAngles{binary(v[0].get<double>()), binary(v[1].get<double>()),
                                             binary(v[2].get<double>())});
            }
            return;
        case PropType::Mesh:
        {
            const std::string name = v.is_string() ? v.get<std::string>() : "";
            if (!v.is_string() || !Mesh::find(name.c_str()))
                return error(at, "unknown mesh " + v.dump() + " (the built-in ones: BoxMesh, PlaneMesh, SphereMesh, "
                                 "CylinderMesh)" + (v.is_string() ? suggest(name, meshNames()) : ""));
            writer_.setMesh(node, p.name, name.c_str());
            return;
        }
        case PropType::Material:
        {
            const std::string name = v.is_string() ? v.get<std::string>() : "";
            if (!v.is_string() || !StandardMaterial3D::find(name.c_str()))
                return error(at, "unknown material " + v.dump() + " (materials are materials/NAME.material.json)" +
                                     (v.is_string() ? suggest(name, materialNames()) : ""));
            writer_.setMesh(node, p.name, name.c_str()); // the same bytes: the name's hash
            return;
        }
        case PropType::CollisionMesh:
        {
            const std::string name = v.is_string() ? v.get<std::string>() : "";
            if (!v.is_string() || !CollisionMesh::find(name.c_str()))
                return error(at, "unknown collision mesh " + v.dump() +
                                     " (a model's node named \"...-col\" or \"...-colonly\" makes one)" +
                                     (v.is_string() ? suggest(name, collisionMeshNames()) : ""));
            writer_.setMesh(node, p.name, name.c_str()); // the same bytes: the name's hash
            return;
        }
        }
    }

    // { "from": path, "signal": name, "to": path, "method": name }; paths are
    // relative to the root ("." is the root itself).
    void addConnection(const json &c, int index)
    {
        std::string label = "connections[" + std::to_string(index) + "]";
        static const std::vector<std::string> KEYS{"from", "signal", "to", "method"};
        if (!c.is_object())
            return error(label, "a connection is { \"from\", \"signal\", \"to\", \"method\" }");
        for (auto it = c.begin(); it != c.end(); ++it)
            if (std::find(KEYS.begin(), KEYS.end(), it.key()) == KEYS.end())
                error(label, "unknown key '" + it.key() + "'" + suggest(it.key(), KEYS));
        for (const std::string &key : KEYS)
            if (!c.contains(key) || !c[key].is_string() || c[key].get<std::string>().empty())
                return error(label, "needs \"" + key + "\"");

        // The two nodes.
        int nodes[2];
        const TypeInfo *types[2];
        const char *ends[2] = {"from", "to"};
        for (int e = 0; e < 2; e++)
        {
            std::string path = c[ends[e]];
            if (path == ".")
                path = "";
            auto found = paths_.find(path);
            if (found == paths_.end())
            {
                std::vector<std::string> known{"."};
                for (auto &[p, i] : paths_)
                    if (!p.empty())
                        known.push_back(p);
                return error(label, std::string("\"") + ends[e] + "\": no node '" + c[ends[e]].get<std::string>() +
                                        "' (paths start at the root, \".\")" + suggest(c[ends[e]], known));
            }
            if (found->second < 0)
                return; // the node was already reported as broken
            nodes[e] = found->second;
            types[e] = types_[path];
        }

        std::string where = label + " " + c["from"].get<std::string>() + "." + c["signal"].get<std::string>() +
                            " -> " + c["to"].get<std::string>() + "." + c["method"].get<std::string>();
        std::string signalName = c["signal"], methodName = c["method"];
        const SignalInfo *signal = types[0]->findSignal(core::hashName(signalName.c_str()));
        const MethodInfo *method = types[1]->findMethod(core::hashName(methodName.c_str()));
        if (gameTypes_)
        {
            // Editor mode: checked against the game's types too, never connected (no game code runs).
            std::string from = c["from"], to = c["to"];
            from = from == "." ? "" : from;
            to = to == "." ? "" : to;
            const bool signalKnown = (signal && signalName == signal->name) ||
                                     (gameTypeAt_.count(from) && gameTypes_->hasSignal(gameTypeAt_[from], signalName));
            const bool methodKnown = (method && methodName == method->name) ||
                                     (gameTypeAt_.count(to) && gameTypes_->hasMethod(gameTypeAt_[to], methodName));
            if (!signalKnown)
                error(where, "no signal '" + signalName + "' on '" + c["from"].get<std::string>() + "'");
            if (!methodKnown)
                error(where, "no method '" + methodName + "' on '" + c["to"].get<std::string>() + "'");
            return;
        }
        bool ok = true;
        if (!signal || signalName != signal->name)
        {
            std::vector<std::string> names = signalNames(*types[0]);
            error(where, std::string(types[0]->name) + " has no signal '" + signalName + "'" +
                             (names.empty() ? " (it has no signals)" : suggest(signalName, names)));
            ok = false;
        }
        if (!method || methodName != method->name)
        {
            std::vector<std::string> names = methodNames(*types[1]);
            error(where, std::string(types[1]->name) + " has no method '" + methodName + "'" +
                             (names.empty() ? " (it has no DL_METHODs)" : suggest(methodName, names)));
            ok = false;
        }
        if (!ok)
            return;
        if (signal->signature != method->signature)
            return error(where, std::string("signal ") + signal->name + argumentsText(*signal->signature) +
                                    " and method " + method->name + argumentsText(*method->signature) +
                                    " must take the same arguments");
        for (const auto &done : connections_)
            if (done == std::tuple{nodes[0], signal, nodes[1], method})
                return error(where, "connected twice");
        connections_.push_back({nodes[0], signal, nodes[1], method});
        writer_.connect(nodes[0], signal->name, nodes[1], method->name);
    }

    // "groups": ["burnable", "enemy"], names the game finds nodes by (Node::addToGroup).
    void addGroups(const json &n, int node, const std::string &where)
    {
        if (!n.contains("groups"))
            return;
        if (!n["groups"].is_array())
            return error(where, "\"groups\" is a list of names, like [\"burnable\"]");
        std::vector<std::string> seen;
        for (const json &g : n["groups"])
        {
            if (!g.is_string() || g.get<std::string>().empty())
            {
                error(where, "\"groups\" holds names, like \"burnable\"");
                continue;
            }
            const std::string group = g;
            if (std::find(seen.begin(), seen.end(), group) != seen.end())
            {
                error(where, "group '" + group + "' is listed twice");
                continue;
            }
            seen.push_back(group);
            // The DS knows a group by its hash only: two names with one hash would be one group.
            auto [known, added] = groupNames_.emplace(core::hashName(group.c_str()), group);
            if (!added && known->second != group)
            {
                error(where, "groups '" + known->second + "' and '" + group + "' have the same ID; rename one");
                continue;
            }
            writer_.addToGroup(node, group.c_str());
        }
    }

    // NodeRef paths can point anywhere in the scene (also later in the file),
    // so they are checked once every node is known.
    void checkPaths()
    {
        for (const PathRef &ref : pathRefs_)
        {
            std::vector<std::string> parts = ref.owner.empty() ? std::vector<std::string>{} : split(ref.owner);
            bool ok = true;
            for (const std::string &segment : split(ref.path))
            {
                if (segment.empty() || segment == ".")
                    continue;
                if (segment == "..")
                {
                    if (parts.empty())
                    {
                        ok = false;
                        break;
                    }
                    parts.pop_back();
                }
                else
                    parts.push_back(segment);
            }
            std::string target;
            for (const std::string &part : parts)
                target += (target.empty() ? "" : "/") + part;
            if (!ok || !paths_.count(target))
                error(ref.where, "path '" + ref.path + "' doesn't lead to a node" +
                                     (ok ? " (it would be '" + target + "' from the root)" : " (goes above the root)"));
        }
    }

    const std::vector<std::string> &sceneNames_; // every scene in the game (empty: not checked)
    std::vector<std::string> fontNames_;         // every font in the game
    const std::vector<std::string> &artNames_;   // the game's imported textures
    std::vector<std::string> soundNames_;        // the game's sounds
    const std::vector<std::string> &mapNames_;   // the game's tile map layers
    const SceneSource &sources_;                 // other scenes, for instances
    const GameTypeTable *gameTypes_;             // editor mode (convertSceneForEditor); else nullptr
    std::map<std::string, std::string> gameTypeAt_; // editor mode: path -> the game type shown as its base
    ConvertResult result_;
    SceneWriter writer_;
    std::map<std::string, int> paths_; // absolute path -> writer index (-1: broken node)
    std::map<std::string, const TypeInfo *> types_; // absolute path -> type (valid nodes)
    std::vector<std::tuple<int, const SignalInfo *, int, const MethodInfo *>> connections_;
    std::map<uint32_t, std::string> groupNames_; // group ID -> the name it was first seen as
    std::vector<PathRef> pathRefs_;
};

// --- Registry export ----------------------------------------------------------------------

json defaultValue(const Property &p, const Node &node)
{
    switch (p.type)
    {
    case PropType::Int:
    {
        int32_t v;
        p.get(node, &v);
        return v;
    }
    case PropType::Bool:
    {
        bool v;
        p.get(node, &v);
        return v;
    }
    case PropType::Fx12:
    {
        fx12 v;
        p.get(node, &v);
        return v.raw() / 4096.0;
    }
    case PropType::Vector2:
    {
        Vector2 v;
        p.get(node, &v);
        return json::array({v.x.raw() / 4096.0, v.y.raw() / 4096.0});
    }
    case PropType::Angle:
    {
        int32_t v;
        p.get(node, &v);
        return v * 360.0 / 32768.0;
    }
    case PropType::Enum:
    {
        int32_t v;
        p.get(node, &v);
        const EnumValue *e = p.enumInfo->find(v);
        return e ? json(e->name) : json(v);
    }
    case PropType::Texture:
    {
        Texture *v;
        p.get(node, &v);
        return v ? json(v->name()) : json(nullptr);
    }
    case PropType::NodePath:
    {
        const char *v;
        p.get(node, &v);
        return v ? json(v) : json(nullptr);
    }
    case PropType::Scene:
    {
        const SceneData *v;
        p.get(node, &v);
        return v ? json(v->name) : json(nullptr);
    }
    case PropType::String:
    {
        const char *v;
        p.get(node, &v);
        return v ? json(utf8FromLatin1(v)) : json(nullptr); // the engine's Latin-1 back to the file's UTF-8
    }
    case PropType::Color:
    {
        Color v;
        p.get(node, &v);
        return colorText(v);
    }
    case PropType::Font:
    {
        const Font *v;
        p.get(node, &v);
        return v ? json(v->name()) : json(nullptr);
    }
    case PropType::Sound:
    {
        const SoundEntry *v;
        p.get(node, &v);
        return v ? json(v->name) : json(nullptr);
    }
    case PropType::TileMap:
    {
        const TileMapData *v;
        p.get(node, &v);
        return v ? json(v->name()) : json(nullptr);
    }
    case PropType::PointList:
    {
        PointList v;
        p.get(node, &v);
        json points = json::array();
        for (int i = 0; i < v.count; i++)
            points.push_back(json::array({v.points[i].x.raw() / 4096.0, v.points[i].y.raw() / 4096.0}));
        return points;
    }
    case PropType::Point3List:
    {
        Point3List v;
        p.get(node, &v);
        json points = json::array();
        for (int i = 0; i < v.count; i++)
            points.push_back(json::array(
                {v.points[i].x.raw() / 4096.0, v.points[i].y.raw() / 4096.0, v.points[i].z.raw() / 4096.0}));
        return points;
    }
    case PropType::Vector3:
    {
        Vector3 v;
        p.get(node, &v);
        return json::array({v.x.raw() / 4096.0, v.y.raw() / 4096.0, v.z.raw() / 4096.0});
    }
    case PropType::EulerAngles:
    {
        EulerAngles v;
        p.get(node, &v);
        return json::array({v.x * 360.0 / 32768.0, v.y * 360.0 / 32768.0, v.z * 360.0 / 32768.0});
    }
    case PropType::Mesh:
    {
        const Mesh *v;
        p.get(node, &v);
        return v ? json(v->name) : json(nullptr);
    }
    case PropType::CollisionMesh:
    {
        const CollisionMesh *v;
        p.get(node, &v);
        return v ? json(v->name) : json(nullptr);
    }
    case PropType::Material:
    {
        StandardMaterial3D *v;
        p.get(node, &v);
        const char *name = StandardMaterial3D::nameOf(v);
        return name ? json(name) : json(nullptr);
    }
    }
    return nullptr;
}

} // namespace

ConvertResult convertScene(const std::string &text, const std::vector<std::string> &sceneNames,
                           const std::vector<std::string> &fontNames, const std::vector<std::string> &artNames,
                           const std::vector<std::string> &soundNames, const std::vector<std::string> &mapNames,
                           const SceneSource &sources)
{
    return Converter(sceneNames, fontNames, artNames, soundNames, mapNames, sources).run(text);
}

ConvertResult convertSceneForEditor(const std::string &text, const GameTypeTable &gameTypes,
                                    const std::vector<std::string> &sceneNames,
                                    const std::vector<std::string> &fontNames,
                                    const std::vector<std::string> &artNames,
                                    const std::vector<std::string> &soundNames,
                                    const std::vector<std::string> &mapNames, const SceneSource &sources)
{
    return Converter(sceneNames, fontNames, artNames, soundNames, mapNames, sources, &gameTypes).run(text);
}

namespace {
ScreenPlan projectPlan = ScreenPlan::standard();
VramRecipe projectRecipe = VramRecipe::twoD();
} // namespace

void setProjectScreenPlan(const ScreenPlan &plan) { projectPlan = plan; }
const ScreenPlan &projectScreenPlan() { return projectPlan; }
void setProjectVramRecipe(const VramRecipe &recipe) { projectRecipe = recipe; }
const VramRecipe &projectVramRecipe() { return projectRecipe; }

bool loadProjectScreenPlan(const std::string &folder, std::vector<std::string> &errors)
{
    projectPlan = ScreenPlan::standard();
    projectRecipe = VramRecipe::twoD();
    setMarkupColors(DL_MARKUP_COLORS_DEFAULT);
    std::ifstream in(folder + "/project.json", std::ios::binary);
    if (!in)
        return true; // no project file: the standard plan
    std::stringstream text;
    text << in.rdbuf();
    ProjectFile project;
    std::vector<std::string> problems;
    if (!readProjectFile(text.str(), project, problems))
    {
        for (const std::string &p : problems)
            errors.push_back("project.json: " + p);
        return false;
    }
    if (project.hasScreenPlan)
        projectPlan = toScreenPlan(project.screenPlan);
    projectRecipe = project.vramRecipe;
    setMarkupColors(projectLimit(project, "markupColors")); // for the art run's bitmap check
    return true;
}

std::string registryJson()
{
    std::vector<const TypeInfo *> types;
    for (const registry::Registrar *r = registry::first(); r; r = r->next)
        types.push_back(r->type);
    std::sort(types.begin(), types.end(),
              [](const TypeInfo *a, const TypeInfo *b) { return std::strcmp(a->name, b->name) < 0; });

    json out;
    out["types"] = json::array();
    std::map<std::string, const EnumInfo *> enums;
    for (const TypeInfo *t : types)
    {
        // A default-constructed instance supplies each property's default value.
        std::vector<std::max_align_t> memory((t->size + sizeof(std::max_align_t) - 1) / sizeof(std::max_align_t));
        Node *instance = t->construct ? t->construct(memory.data()) : nullptr;

        json type;
        type["name"] = t->name;
        type["base"] = t->base ? json(t->base->name) : json(nullptr);
        type["constructible"] = t->construct != nullptr;
        type["properties"] = json::array();
        for (int i = 0; i < t->propertyCount; i++)
        {
            const Property &p = t->properties[i];
            json prop;
            prop["name"] = p.name;
            prop["type"] = propTypeName(p.type);
            if (p.enumInfo)
            {
                prop["enum"] = p.enumInfo->name;
                enums[p.enumInfo->name] = p.enumInfo;
            }
            if (instance)
                prop["default"] = defaultValue(p, *instance);
            type["properties"].push_back(prop);
        }
        type["signals"] = json::array();
        for (int i = 0; i < t->signalCount; i++)
            type["signals"].push_back({{"name", t->signals[i].name}, {"args", argumentsText(*t->signals[i].signature)}});
        type["methods"] = json::array();
        for (int i = 0; i < t->methodCount; i++)
            type["methods"].push_back({{"name", t->methods[i].name}, {"args", argumentsText(*t->methods[i].signature)}});
        out["types"].push_back(type);
        if (instance)
            instance->~Node();
    }

    out["enums"] = json::array();
    for (auto &[name, info] : enums)
    {
        json e;
        e["name"] = name;
        e["values"] = json::array();
        for (int i = 0; i < info->count; i++)
            e["values"].push_back({{"name", info->values[i].name}, {"value", info->values[i].value}});
        out["enums"].push_back(e);
    }

    out["fonts"] = json::array();
    for (const std::string &name : compiledFontNames())
        out["fonts"].push_back({{"name", name}, {"lineHeight", Font::find(name.c_str())->lineHeight()}});
    out["sounds"] = json::array();
    for (const std::string &name : compiledSoundNames())
        out["sounds"].push_back({{"name", name},
                                 {"kind", audio::isMusic(*audio::find(name.c_str())) ? "music" : "effect"}});
    out["textures"] = json::array();
    for (const std::string &name : textureNames())
    {
        const Texture *t = Texture::find(name.c_str());
        out["textures"].push_back({{"name", name}, {"width", t->width()}, {"height", t->height()}});
    }
    return out.dump(2) + "\n";
}
