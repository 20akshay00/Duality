#include "editor/project/node_types/type_catalog.h"

#include <algorithm>
#include <set>

namespace {

using Json = nlohmann::ordered_json;

std::string str(const Json &j, const char *key)
{
    return j.contains(key) && j[key].is_string() ? j[key].get<std::string>() : "";
}

const Json *byName(const Json &list, const std::string &name)
{
    if (list.is_array())
        for (const Json &e : list)
            if (str(e, "name") == name)
                return &e;
    return nullptr;
}

void members(const Json &from, const char *key, const char *typeKey, const Json *docs,
             std::vector<CatalogMember> &out)
{
    if (!from.contains(key) || !from[key].is_array())
        return;
    for (const Json &m : from[key])
    {
        CatalogMember c;
        c.name = str(m, "name");
        c.type = str(m, typeKey);
        if (m.contains("default"))
            c.defaultValue = m["default"];
        c.enumName = str(m, "enum");
        if (docs)
            if (const Json *d = byName((*docs)["members"], c.name))
            {
                c.summary = str(*d, "summary");
                c.details = str(*d, "details");
                c.signature = str(*d, "signature");
                c.setter = str(*d, "setter");
                if (d->contains("hints") && (*d)["hints"].is_object())
                {
                    const Json &h = (*d)["hints"];
                    if (h.contains("range") && h["range"].is_array() && h["range"].size() >= 2)
                    {
                        c.hasRange = true;
                        c.rangeMin = h["range"][0].get<double>();
                        c.rangeMax = h["range"][1].get<double>();
                        c.rangeStep = h["range"].size() > 2 ? h["range"][2].get<double>() : 0;
                    }
                    c.layerFlags = str(h, "flags") == "layers";
                    c.meshLayerFlags = str(h, "flags") == "meshLayers";
                    c.multiline = h.contains("multiline");
                    c.screenLayer = h.contains("screenLayer");
                    c.animation = h.contains("animation");
                    c.bone = h.contains("bone");
                    c.story = h.contains("story");
                    c.group = str(h, "group");
                    if (h.contains("showIf") && h["showIf"].is_object())
                    {
                        c.showIf = str(h["showIf"], "property");
                        if (h["showIf"].contains("values") && h["showIf"]["values"].is_array())
                            for (const Json &v : h["showIf"]["values"])
                                if (v.is_string())
                                    c.showIfValues.push_back(v.get<std::string>());
                    }
                }
            }
        out.push_back(c);
    }
}

// docs.json's CODE entries in `from[key]`.
std::vector<CatalogCode> codeList(const Json &from, const char *key)
{
    std::vector<CatalogCode> out;
    if (!from.contains(key) || !from[key].is_array())
        return out;
    for (const Json &e : from[key])
    {
        if (!e.is_object())
            continue;
        CatalogCode c;
        c.name = str(e, "name");
        c.qualified = str(e, "qualified");
        c.kind = str(e, "kind");
        c.signature = str(e, "signature");
        c.summary = str(e, "summary");
        c.details = str(e, "details");
        c.isVirtual = e.value("virtual", false);
        c.isStatic = e.value("static", false);
        if (e.contains("values") && e["values"].is_array())
            for (const Json &v : e["values"])
                if (v.is_object())
                    c.values.push_back({str(v, "name"), str(v, "summary")});
        out.push_back(std::move(c));
    }
    return out;
}

} // namespace

bool TypeCatalog::load(const std::string &registryJson, const std::string &docsJson, std::string &error)
{
    types_.clear();
    enums_.clear();
    pages_.clear();
    const Json registry = Json::parse(registryJson, nullptr, false);
    if (!registry.is_object() || !registry.contains("types") || !registry["types"].is_array())
    {
        error = "not a registry.json (no \"types\")";
        return false;
    }
    Json docs = docsJson.empty() ? Json() : Json::parse(docsJson, nullptr, false);
    if (!docs.is_object())
        docs = Json::object();
    const Json noDocs = Json::array();
    const Json &typeDocs = docs.contains("types") ? docs["types"] : noDocs;
    const Json &enumDocs = docs.contains("enums") ? docs["enums"] : noDocs;

    for (const Json &t : registry["types"])
    {
        CatalogType c;
        c.name = str(t, "name");
        c.base = str(t, "base");
        c.constructible = t.value("constructible", false);
        const Json *d = byName(typeDocs, c.name);
        if (d)
        {
            c.summary = str(*d, "summary");
            c.details = str(*d, "details");
            c.file = str(*d, "file");
            c.line = d->value("line", 0);
            c.code = codeList(*d, "code");
        }
        members(t, "properties", "type", d, c.properties);
        members(t, "signals", "args", d, c.signals);
        members(t, "methods", "args", d, c.methods);
        types_.push_back(std::move(c));
    }
    if (registry.contains("enums") && registry["enums"].is_array())
        for (const Json &e : registry["enums"])
        {
            CatalogEnum c;
            c.name = str(e, "name");
            const Json *d = byName(enumDocs, c.name);
            if (d)
                c.summary = str(*d, "summary");
            if (e.contains("values") && e["values"].is_array())
                for (const Json &v : e["values"])
                {
                    c.values.push_back(str(v, "name"));
                    const Json *vd = d && d->contains("values") ? byName((*d)["values"], c.values.back()) : nullptr;
                    c.valueSummaries.push_back(vd ? str(*vd, "summary") : "");
                }
            enums_.push_back(std::move(c));
        }
    if (docs.contains("pages") && docs["pages"].is_array())
        for (const Json &p : docs["pages"])
        {
            if (!p.is_object())
                continue;
            CatalogPage c;
            c.name = str(p, "name");
            c.summary = str(p, "summary");
            c.details = str(p, "details");
            c.file = str(p, "file");
            c.entries = codeList(p, "entries");
            pages_.push_back(std::move(c));
        }
    std::sort(types_.begin(), types_.end(), [](const CatalogType &a, const CatalogType &b) { return a.name < b.name; });
    std::sort(pages_.begin(), pages_.end(), [](const CatalogPage &a, const CatalogPage &b) { return a.name < b.name; });
    return true;
}

const CatalogPage *TypeCatalog::findPage(const std::string &name) const
{
    for (const CatalogPage &p : pages_)
        if (p.name == name)
            return &p;
    return nullptr;
}

void TypeCatalog::add(CatalogType type)
{
    types_.erase(std::remove_if(types_.begin(), types_.end(), [&](const CatalogType &t) { return t.name == type.name; }),
                 types_.end());
    const auto at = std::lower_bound(types_.begin(), types_.end(), type.name,
                                     [](const CatalogType &t, const std::string &n) { return t.name < n; });
    types_.insert(at, std::move(type));
}

const CatalogType *TypeCatalog::find(const std::string &name) const
{
    // types_ is sorted by name (load, add): the panels ask many times a frame.
    const auto at = std::lower_bound(types_.begin(), types_.end(), name,
                                     [](const CatalogType &t, const std::string &n) { return t.name < n; });
    return at != types_.end() && at->name == name ? &*at : nullptr;
}

const CatalogEnum *TypeCatalog::findEnum(const std::string &name) const
{
    for (const CatalogEnum &e : enums_)
        if (e.name == name)
            return &e;
    return nullptr;
}

bool TypeCatalog::isA(const std::string &type, const std::string &base) const
{
    // A broken registry (a loop of bases) can't loop forever: a chain has at most every type once.
    size_t steps = 0;
    for (const CatalogType *t = find(type); t && steps++ < types_.size(); t = find(t->base))
        if (t->name == base)
            return true;
    return false;
}

bool TypeCatalog::isNodeRef(const std::string &type, const std::string &property) const
{
    for (const CatalogType *t : chain(type))
        for (const CatalogMember &p : t->properties)
            if (p.name == property)
                return p.type == "NodePath";
    return false;
}

std::vector<const CatalogType *> TypeCatalog::chain(const std::string &type) const
{
    std::vector<const CatalogType *> out;
    for (const CatalogType *t = find(type); t && std::find(out.begin(), out.end(), t) == out.end(); t = find(t->base))
        out.insert(out.begin(), t);
    return out;
}

std::vector<const CatalogType *> TypeCatalog::childrenOf(const std::string &base) const
{
    std::vector<const CatalogType *> out;
    for (const CatalogType &t : types_)
        if (t.base == base && t.name != base)
            out.push_back(&t);
    return out;
}
