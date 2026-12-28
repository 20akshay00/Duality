#include "editor/document/scene_queries/scene_paths.h"

#include <algorithm>
#include <cctype>

namespace scene_paths {

namespace {

std::string text(const OrderedJson &o, const char *key, const char *otherwise)
{
    return o.contains(key) && o[key].is_string() ? o[key].get<std::string>() : otherwise;
}

void moveString(OrderedJson &object, const char *key, const std::string &from, const std::string &to)
{
    if (object.contains(key) && object[key].is_string())
        object[key] = moved(object[key].get<std::string>(), from, to);
}

// "a/b" -> a, b (empty names left out).
std::vector<std::string> segments(const std::string &path)
{
    std::vector<std::string> out;
    size_t start = 0;
    while (start <= path.size())
    {
        const size_t slash = std::min(path.find('/', start), path.size());
        if (slash > start)
            out.push_back(path.substr(start, slash - start));
        start = slash + 1;
    }
    return out;
}

} // namespace

std::string nameOf(const SceneFile &file, int node) { return text(file.nodes[size_t(node)].value, "name", ""); }

std::string pathOf(const SceneFile &file, int node)
{
    if (node <= 0)
        return "";
    const std::string parent = text(file.nodes[size_t(node)].value, "parent", ".");
    return parent == "." ? nameOf(file, node) : parent + "/" + nameOf(file, node);
}

int find(const SceneFile &file, const std::string &path)
{
    for (int i = 0; i < int(file.nodes.size()); i++)
        if (pathOf(file, i) == path)
            return i;
    return -1;
}

int owner(const SceneFile &file, const std::string &path, std::string &inner)
{
    // The longest prefix of the path (whole names) that is a node of the file.
    std::string prefix = path;
    while (true)
    {
        const int node = find(file, prefix);
        if (node >= 0)
        {
            inner = prefix.size() == path.size() ? "" : path.substr(prefix.empty() ? 0 : prefix.size() + 1);
            // Only an instance has insides: a path below any other node is one this file doesn't have.
            if (!inner.empty() && !file.nodes[size_t(node)].value.contains("instance"))
                return -1;
            return node;
        }
        if (prefix.empty())
            return -1;
        const size_t slash = prefix.rfind('/');
        prefix = slash == std::string::npos ? "" : prefix.substr(0, slash);
    }
}

bool isInside(const std::string &path, const std::string &ancestor)
{
    if (ancestor.empty())
        return true; // everything is inside the root
    return path == ancestor ||
           (path.size() > ancestor.size() && path.compare(0, ancestor.size(), ancestor) == 0 && path[ancestor.size()] == '/');
}

std::string moved(const std::string &path, const std::string &from, const std::string &to)
{
    if (path == from)
        return to;
    if (isInside(path, from) && !from.empty())
        return to + path.substr(from.size());
    return path;
}

std::vector<int> children(const SceneFile &file, int node)
{
    return childrenAt(file, node <= 0 ? "" : pathOf(file, node));
}

std::vector<int> childrenAt(const SceneFile &file, const std::string &parentPath)
{
    std::vector<int> out;
    for (int i = 1; i < int(file.nodes.size()); i++)
    {
        const std::string parent = text(file.nodes[size_t(i)].value, "parent", ".");
        if (parent == (parentPath.empty() ? "." : parentPath))
            out.push_back(i);
    }
    return out;
}

std::string placePath(const SceneFile &file, int node, const std::string &inner)
{
    const std::string path = node <= 0 ? "" : pathOf(file, node);
    if (inner.empty())
        return path;
    return path.empty() ? inner : path + "/" + inner;
}

std::vector<int> subtree(const SceneFile &file, int node)
{
    if (node == 0)
    {
        std::vector<int> all(file.nodes.size());
        for (size_t i = 0; i < all.size(); i++)
            all[i] = int(i);
        return all;
    }
    std::vector<int> out;
    const std::string path = pathOf(file, node);
    for (int i = 1; i < int(file.nodes.size()); i++)
        if (isInside(pathOf(file, i), path))
            out.push_back(i);
    return out;
}

std::string uniqueChildName(const SceneFile &file, int parent, const std::string &base, int except)
{
    return uniqueChildNameAt(file, parent <= 0 ? "" : pathOf(file, parent), base, except);
}

std::string uniqueChildNameAt(const SceneFile &file, const std::string &parentPath, const std::string &base, int except,
                              const std::vector<std::string> &alsoTaken)
{
    std::vector<std::string> taken = alsoTaken;
    for (int c : childrenAt(file, parentPath))
        if (c != except)
            taken.push_back(nameOf(file, c));
    auto free = [&](const std::string &n) { return std::find(taken.begin(), taken.end(), n) == taken.end(); };
    if (free(base))
        return base;
    // "coin" -> coin2, coin3; "coin7" -> coin8 ... (Godot's way: count on from a trailing number)
    size_t digits = base.size();
    while (digits > 0 && std::isdigit(static_cast<unsigned char>(base[digits - 1])))
        digits--;
    const std::string stem = base.substr(0, digits);
    int n = digits < base.size() ? std::stoi(base.substr(digits)) + 1 : 2;
    while (!free(stem + std::to_string(n)))
        n++;
    return stem + std::to_string(n);
}

void movePaths(SceneFile &file, const std::string &from, const std::string &to, const std::vector<int> &except)
{
    for (int i = 1; i < int(file.nodes.size()); i++)
        if (std::find(except.begin(), except.end(), i) == except.end())
            moveString(file.nodes[size_t(i)].value, "parent", from, to);
    for (SceneFileEntry &c : file.connections)
    {
        moveString(c.value, "from", from, to);
        moveString(c.value, "to", from, to);
    }
}

int insertionIndex(const SceneFile &file, int parent, int position)
{
    return insertionIndexAt(file, parent <= 0 ? "" : pathOf(file, parent), position);
}

int insertionIndexAt(const SceneFile &file, const std::string &parentPath, int position)
{
    const std::vector<int> kids = childrenAt(file, parentPath);
    if (position < 0 || position > int(kids.size()))
        position = int(kids.size());
    if (position == 0)
    {
        // Right after the parent: its first child (inside an instance: after the instance).
        std::string inner;
        const int parent = parentPath.empty() ? 0 : owner(file, parentPath, inner);
        return std::max(parent, 0) + 1;
    }
    // After the whole subtree of the child before it.
    const std::vector<int> before = subtree(file, kids[size_t(position - 1)]);
    return *std::max_element(before.begin(), before.end()) + 1;
}

std::vector<int> outermost(const SceneFile &file, std::vector<int> nodes)
{
    std::sort(nodes.begin(), nodes.end());
    nodes.erase(std::unique(nodes.begin(), nodes.end()), nodes.end());
    if (!nodes.empty() && nodes[0] == 0)
        return {0}; // the root holds everything
    std::vector<int> out;
    std::vector<std::string> paths;
    for (int n : nodes)
    {
        if (n < 0 || n >= int(file.nodes.size()))
            continue;
        const std::string p = pathOf(file, n);
        if (std::none_of(paths.begin(), paths.end(), [&](const std::string &q) { return isInside(p, q); }))
        {
            out.push_back(n);
            paths.push_back(p);
        }
    }
    return out;
}

std::string relativePath(const std::string &from, const std::string &to)
{
    const std::vector<std::string> a = segments(from), b = segments(to);
    size_t common = 0;
    while (common < a.size() && common < b.size() && a[common] == b[common])
        common++;
    std::string out;
    for (size_t i = common; i < a.size(); i++)
        out += out.empty() ? ".." : "/..";
    for (size_t i = common; i < b.size(); i++)
        out += (out.empty() ? "" : "/") + b[i];
    return out.empty() ? "." : out;
}

std::optional<std::string> pathFrom(const std::string &from, const std::string &relative)
{
    std::vector<std::string> at = segments(from);
    for (const std::string &segment : segments(relative))
    {
        if (segment == ".")
            continue;
        if (segment != "..")
            at.push_back(segment);
        else if (at.empty())
            return std::nullopt;
        else
            at.pop_back();
    }
    std::string out;
    for (const std::string &name : at)
        out += (out.empty() ? "" : "/") + name;
    return out;
}

std::vector<int> selfAndAncestors(const SceneFile &file, int node)
{
    std::vector<int> chain;
    if (node < 0 || node >= int(file.nodes.size()))
        return chain;
    chain.push_back(node);
    std::string path = pathOf(file, node);
    while (!path.empty())
    {
        const size_t slash = path.rfind('/');
        path = slash == std::string::npos ? "" : path.substr(0, slash);
        const int up = find(file, path);
        if (up < 0)
            break;
        chain.push_back(up);
    }
    return chain;
}

} // namespace scene_paths
