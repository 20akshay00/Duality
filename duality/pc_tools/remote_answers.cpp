#include "duality/pc_tools/remote_answers.h"
#include "duality/asset_pipeline/fonts/latin1_text.h"
#include "duality/asset_pipeline/project/color_text.h"
#include "duality/asset_pipeline/scenes/property_json.h"
#include "duality/core/color.h"
#include "duality/core/math/linalg/euler_angles.h"
#include "duality/core/math/linalg/vector2.h"
#include "duality/core/math/linalg/vector3.h"
#include "duality/nodes/2d/text/rich_text_label.h"
#include "duality/nodes/object/node.h"
#include "duality/nodes/object/registry.h"
#include <cmath>
#include <cstdint>
#include <cstring>
#include <deque>
#include <set>

using json = nlohmann::json;

namespace {

uint64_t idOf(const Node &node) { return uint64_t(reinterpret_cast<uintptr_t>(&node)); }

json treeOf(const Node &node)
{
    json children = json::array();
    for (Node &child : node.children())
        children.push_back(treeOf(child));
    return {{"id", idOf(node)}, {"name", node.name()}, {"type", node.type().name}, {"children", std::move(children)}};
}

// The node with this id under one of the roots: a walk, so a freed node is never touched.
Node *find(Node *node, uint64_t id)
{
    if (!node)
        return nullptr;
    if (idOf(*node) == id)
        return node;
    for (Node &child : node->children())
        if (Node *found = find(&child, id))
            return found;
    return nullptr;
}

// Each property once, the most derived type's first (as TypeInfo::findProperty finds them).
template <typename Visit> void forEachProperty(const Node &node, Visit visit)
{
    std::set<std::string> seen;
    for (const TypeInfo *t = &node.type(); t; t = t->base)
        for (int i = 0; i < t->propertyCount; i++)
            if (seen.insert(t->properties[i].name).second)
                visit(t->properties[i]);
}

std::string pathOf(const Node &node)
{
    if (!node.parent())
        return ".";
    std::string path = node.name();
    for (const Node *p = node.parent(); p->parent(); p = p->parent())
        path = std::string(p->name()) + "/" + path;
    return path;
}

Node *findPath(const remote_answers::SceneRoots &roots, const std::string &path)
{
    for (Node *root : {roots.main, roots.sub})
        if (root)
            if (Node *node = path == "." ? root : root->findNode(path.c_str()))
                return node;
    return nullptr;
}

// The values of the properties a request lists; "" or what is wrong with the list.
std::string listedValues(const Node &node, const json &names, json &values)
{
    values = json::object();
    if (!names.is_array())
        return "\"properties\" is a list of names";
    for (const json &name : names)
    {
        const std::string text = name.is_string() ? name.get<std::string>() : "";
        const Property *p = node.type().findProperty(text.c_str());
        if (!p || !p->get)
            return std::string("a ") + node.type().name + " has no property '" + text + "'";
        values[text] = propertyJson(*p, node);
    }
    return "";
}

// "nodes": every node of the type, or derived from it, under `node`. "" or why not.
std::string addNodes(const Node &node, const TypeInfo *type, const json &names, json &out)
{
    if (!type || node.type().inherits(*type))
    {
        json values;
        if (const std::string problem = listedValues(node, names, values); !problem.empty())
            return problem;
        out.push_back({{"id", idOf(node)}, {"path", pathOf(node)}, {"type", node.type().name}, {"values", std::move(values)}});
    }
    for (Node &child : node.children())
        if (const std::string problem = addNodes(child, type, names, out); !problem.empty())
            return problem;
    return "";
}

json nodeAnswer(const Node &node)
{
    json values = json::object(), readOnly = json::array();
    forEachProperty(node, [&](const Property &p) {
        if (!p.get)
            return;
        values[p.name] = propertyJson(p, node);
        if (!remote_answers::liveEditable(node.type(), p))
            readOnly.push_back(p.name);
    });
    return {{"node", idOf(node)}, {"type", node.type().name}, {"values", std::move(values)},
            {"readOnly", std::move(readOnly)}};
}

// An answer's text; a name or text that isn't UTF-8 shows replacement characters, never throws.
std::string line(const json &answer) { return answer.dump(-1, ' ', false, json::error_handler_t::replace); }

constexpr double FX12_LIMIT = 524288.0;
bool fits(const json &v) { return v.is_number() && std::fabs(v.get<double>()) < FX12_LIMIT; }
fx12 toFx12(const json &v) { return fx12::fromRaw(int32_t(std::llround(v.get<double>() * 4096))); }
// Degrees -> binary radians, wrapped to one turn (32768 = 360 degrees), as the converter does.
int toBinaryRadians(const json &v) { return int(std::llround(v.get<double>() * 32768.0 / 360.0)) & 0x7FFF; }
bool numbers(const json &v, size_t count, bool fx)
{
    if (!v.is_array() || v.size() != count)
        return false;
    for (const json &n : v)
        if (fx ? !fits(n) : !n.is_number())
            return false;
    return true;
}

} // namespace

namespace remote_answers {

bool liveEditable(const TypeInfo &type, const Property &p)
{
    if (!p.set)
        return false;
    switch (p.type)
    {
    case PropType::Int:
    case PropType::Bool:
    case PropType::Fx12:
    case PropType::Vector2:
    case PropType::Vector3:
    case PropType::Angle:
    case PropType::EulerAngles:
    case PropType::Enum:
    case PropType::Color: return true;
    case PropType::String: return !(type.inherits(RichTextLabel::TYPE) && std::strcmp(p.name, "text") == 0);
    default: return false;
    }
}

std::string setFromJson(Node &node, const Property &p, const json &v)
{
    if (!liveEditable(node.type(), p))
        return std::string("a ") + node.type().name + "'s " + p.name + " can't be changed while the game runs";
    switch (p.type)
    {
    case PropType::Int:
    {
        if (!v.is_number_integer() || v.get<int64_t>() < INT32_MIN || v.get<int64_t>() > INT32_MAX)
            return "expected a whole number";
        const int32_t value = int32_t(v.get<int64_t>());
        p.set(node, &value);
        return "";
    }
    case PropType::Bool:
    {
        if (!v.is_boolean())
            return "expected true or false";
        const bool value = v.get<bool>();
        p.set(node, &value);
        return "";
    }
    case PropType::Fx12:
    {
        if (!fits(v))
            return "expected a number below 524288 in size";
        const fx12 value = toFx12(v);
        p.set(node, &value);
        return "";
    }
    case PropType::Vector2:
    {
        if (!numbers(v, 2, true))
            return "expected [x, y]";
        Vector2 value;
        value.x = toFx12(v[0]);
        value.y = toFx12(v[1]);
        p.set(node, &value);
        return "";
    }
    case PropType::Vector3:
    {
        if (!numbers(v, 3, true))
            return "expected [x, y, z]";
        Vector3 value;
        value.x = toFx12(v[0]);
        value.y = toFx12(v[1]);
        value.z = toFx12(v[2]);
        p.set(node, &value);
        return "";
    }
    case PropType::Angle:
    {
        if (!v.is_number())
            return "expected an angle in degrees";
        const int32_t value = toBinaryRadians(v);
        p.set(node, &value);
        return "";
    }
    case PropType::EulerAngles:
    {
        if (!numbers(v, 3, false))
            return "expected angles in degrees [x, y, z]";
        const EulerAngles value{toBinaryRadians(v[0]), toBinaryRadians(v[1]), toBinaryRadians(v[2])};
        p.set(node, &value);
        return "";
    }
    case PropType::Enum:
    {
        const EnumValue *e = v.is_string() && p.enumInfo ? p.enumInfo->find(v.get<std::string>().c_str()) : nullptr;
        if (!e)
            return line(v) + " is not a " + (p.enumInfo ? p.enumInfo->name : "value of this enum");
        const int32_t value = e->value;
        p.set(node, &value);
        return "";
    }
    case PropType::Color:
    {
        Color value;
        if (!v.is_string() || !parseColor(v.get<std::string>(), value))
            return "expected a colour like \"#ffcc00\"";
        p.set(node, &value);
        return "";
    }
    case PropType::String:
    {
        std::string latin1, problem;
        if (!v.is_string() || v.get<std::string>().find('\0') != std::string::npos)
            return "expected text in quotes";
        if (!latin1FromUtf8(v.get<std::string>(), latin1, problem))
            return problem;
        // A setter may keep the pointer, as it keeps a scene file's text: the edits' texts live
        // until the host quits (a person's typing, so the total stays small).
        static std::deque<std::string> texts;
        const char *value = texts.emplace_back(std::move(latin1)).c_str();
        p.set(node, &value);
        return "";
    }
    default: return "not a value that can be set here";
    }
}

std::string place(const std::vector<std::string> &scenes, const std::array<int, 4> &window)
{
    return line(json{{"scenes", scenes}, {"window", window}});
}

std::string answer(const SceneRoots &roots, std::string_view request)
{
    const json r = json::parse(request, nullptr, false);
    const std::string ask = r.is_object() && r.contains("ask") && r["ask"].is_string() ? r["ask"].get<std::string>() : "";
    if (ask == "tree")
    {
        json trees = json::array();
        for (auto [root, engine] : {std::pair{roots.main, "Main"}, std::pair{roots.sub, "Sub"}})
            if (root)
            {
                json tree = treeOf(*root);
                tree["engine"] = engine;
                trees.push_back(std::move(tree));
            }
        return line(json{{"tree", std::move(trees)}});
    }
    if (ask == "nodes")
    {
        const std::string name = r.contains("type") && r["type"].is_string() ? r["type"].get<std::string>() : "";
        const TypeInfo *type = name.empty() ? nullptr : registry::find(name.c_str());
        if (r.contains("type") && !type)
            return line(json{{"error", "no node type '" + name + "'"}});
        json nodes = json::array();
        for (const Node *root : {roots.main, roots.sub})
            if (root)
                if (const std::string problem = addNodes(*root, type, r.value("properties", json::array()), nodes); !problem.empty())
                    return line(json{{"error", problem}});
        return line(json{{"nodes", std::move(nodes)}});
    }
    const bool byId = r.is_object() && r.contains("id") && r["id"].is_number_unsigned();
    const bool byPath = r.is_object() && r.contains("path") && r["path"].is_string();
    if ((ask == "node" || ask == "set") && (byId || byPath))
    {
        Node *node = nullptr;
        if (byId)
        {
            const uint64_t id = r["id"].get<uint64_t>();
            node = find(roots.main, id);
            if (!node)
                node = find(roots.sub, id);
            if (!node)
                return line(json{{"node", id}, {"gone", true}});
        }
        else if (node = findPath(roots, r["path"].get<std::string>()); !node)
            return line(json{{"error", "no node '" + r["path"].get<std::string>() + "'"}});
        std::string error;
        if (ask == "set")
        {
            const std::string name = r.contains("property") && r["property"].is_string() ? r["property"].get<std::string>() : "";
            const Property *p = node->type().findProperty(name.c_str());
            if (!p)
                error = std::string("a ") + node->type().name + " has no property '" + name + "'";
            else
                error = setFromJson(*node, *p, r.contains("value") ? r["value"] : json());
        }
        json a;
        if (r.contains("properties"))
        {
            json values;
            if (const std::string problem = listedValues(*node, r["properties"], values); !problem.empty() && error.empty())
                error = problem;
            a = {{"node", idOf(*node)}, {"type", node->type().name}, {"values", std::move(values)}};
        }
        else
            a = nodeAnswer(*node);
        if (ask == "set")
            a["edited"] = r.value("property", "");
        if (!error.empty())
            a["error"] = error;
        return line(a);
    }
    return line(json{{"error", "not a request"}});
}

} // namespace remote_answers
