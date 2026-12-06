#include "editor/project/node_types/signal_connections.h"

#include <algorithm>
#include <cctype>

namespace {

std::string text(const OrderedJson &o, const char *key)
{
    return o.is_object() && o.contains(key) && o[key].is_string() ? o[key].get<std::string>() : "";
}

// Signals or methods along the chain, the type's own first, each name once.
std::vector<CatalogMember> along(const TypeCatalog &catalog, const std::string &type, bool signals)
{
    std::vector<CatalogMember> out;
    std::vector<const CatalogType *> chain = catalog.chain(type);
    std::reverse(chain.begin(), chain.end());
    for (const CatalogType *t : chain)
        for (const CatalogMember &m : signals ? t->signals : t->methods)
            if (std::none_of(out.begin(), out.end(), [&](const CatalogMember &o) { return o.name == m.name; }))
                out.push_back(m);
    return out;
}

std::string trim(std::string s)
{
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front())))
        s.erase(s.begin());
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back())))
        s.pop_back();
    return s;
}

// "Player&" -> "player", "const Vector2 &" -> "vector2", "int" -> "value".
std::string argumentName(std::string type)
{
    for (const char *drop : {"const ", "&", "*"})
        for (size_t at; (at = type.find(drop)) != std::string::npos;)
            type.erase(at, std::string(drop).size());
    type = trim(type);
    if (const size_t colons = type.rfind("::"); colons != std::string::npos)
        type = type.substr(colons + 2);
    if (type.empty() || std::islower(static_cast<unsigned char>(type[0])))
        return "value"; // int, bool, fx12, uint8_t ...
    type[0] = char(std::tolower(static_cast<unsigned char>(type[0])));
    return type;
}

} // namespace

std::string connectionNodePath(const std::string &nodePath) { return nodePath.empty() ? "." : nodePath; }

std::vector<int> connectionsFrom(const SceneFile &file, const std::string &nodePath, const std::string &signal)
{
    std::vector<int> out;
    const std::string from = connectionNodePath(nodePath);
    for (size_t i = 0; i < file.connections.size(); ++i)
    {
        const OrderedJson &c = file.connections[i].value;
        if (text(c, "from") == from && (signal.empty() || text(c, "signal") == signal))
            out.push_back(int(i));
    }
    return out;
}

std::vector<int> connectionsTo(const SceneFile &file, const std::string &nodePath)
{
    std::vector<int> out;
    const std::string to = connectionNodePath(nodePath);
    for (size_t i = 0; i < file.connections.size(); ++i)
        if (text(file.connections[i].value, "to") == to)
            out.push_back(int(i));
    return out;
}

std::vector<CatalogMember> allSignals(const TypeCatalog &catalog, const std::string &type)
{
    return along(catalog, type, true);
}

std::vector<CatalogMember> allMethods(const TypeCatalog &catalog, const std::string &type)
{
    return along(catalog, type, false);
}

std::vector<CatalogMember> methodsFitting(const TypeCatalog &catalog, const std::string &type, const std::string &args)
{
    std::vector<CatalogMember> out;
    for (const CatalogMember &m : allMethods(catalog, type))
        if (m.type == args)
            out.push_back(m);
    return out;
}

std::string methodStub(const std::string &method, const std::string &args)
{
    // "(Player&, int)" -> the parameters, each named.
    std::string inner = args;
    if (!inner.empty() && inner.front() == '(')
        inner.erase(0, 1);
    if (!inner.empty() && inner.back() == ')')
        inner.pop_back();
    std::vector<std::string> types;
    size_t from = 0;
    int depth = 0;
    for (size_t i = 0; i <= inner.size(); ++i)
    {
        if (i < inner.size() && (inner[i] == '<' || inner[i] == '('))
            ++depth;
        else if (i < inner.size() && (inner[i] == '>' || inner[i] == ')'))
            --depth;
        else if (i == inner.size() || (inner[i] == ',' && depth == 0))
        {
            if (const std::string t = trim(inner.substr(from, i - from)); !t.empty())
                types.push_back(t);
            from = i + 1;
        }
    }
    std::string params;
    std::vector<std::string> used;
    for (const std::string &t : types)
    {
        std::string name = argumentName(t);
        const std::string base = name;
        for (int n = 2; std::find(used.begin(), used.end(), name) != used.end(); ++n)
            name = base + std::to_string(n);
        used.push_back(name);
        // "Player&" -> "Player &player"
        std::string written = t;
        if (!written.empty() && (written.back() == '&' || written.back() == '*'))
        {
            const char mark = written.back();
            written.pop_back();
            written = trim(written) + " " + mark + name;
        }
        else
            written += " " + name;
        params += (params.empty() ? "" : ", ") + written;
    }
    return "void " + method + "(" + params + ")\n{\n}";
}
