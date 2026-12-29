#include "duality/asset_pipeline/source_code/limit_reach.h"

#include <cctype>
#include <string_view>
#include <vector>

namespace {

constexpr const char LIMITS_HEADER[] = "duality/core/memory/engine_limits.h";

bool isNameChar(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; }

std::string_view withoutIndent(std::string_view line)
{
    const size_t first = line.find_first_not_of(" \t");
    return first == std::string_view::npos ? std::string_view() : line.substr(first);
}

// The line without its // comment. One after a quote stays: that // may be in a string.
std::string_view withoutComment(std::string_view line)
{
    const size_t comment = line.find("//");
    return comment < line.find('"') ? line.substr(0, comment) : line;
}

// Calls `use` with each line, without its indent and its comment.
template <typename Use> void eachCodeLine(std::string_view text, Use use)
{
    while (!text.empty())
    {
        const size_t end = text.find('\n');
        use(withoutComment(withoutIndent(text.substr(0, end))));
        text = end == std::string_view::npos ? std::string_view() : text.substr(end + 1);
    }
}

// Calls `use` with each DL_ name in the line.
template <typename Use> void eachEngineName(std::string_view line, Use use)
{
    for (size_t at = 0; (at = line.find("DL_", at)) != std::string_view::npos;)
    {
        size_t end = at;
        while (end < line.size() && isNameChar(line[end]))
            end++;
        if (at == 0 || !isNameChar(line[at - 1]))
            use(std::string(line.substr(at, end - at)));
        at = end;
    }
}

// The path in an #include line, "" for any other line.
std::string includedPath(std::string_view line)
{
    if (!line.starts_with('#'))
        return "";
    line = withoutIndent(line.substr(1));
    if (!line.starts_with("include"))
        return "";
    line = withoutIndent(line.substr(7));
    if (line.empty() || (line[0] != '"' && line[0] != '<'))
        return "";
    const size_t end = line.find(line[0] == '"' ? '"' : '>', 1);
    return end == std::string_view::npos ? "" : std::string(line.substr(1, end - 1));
}

} // namespace

std::set<std::string> filesReachedByLimits(const std::map<std::string, std::string> &files,
                                           const std::set<std::string> &macros)
{
    std::set<std::string> reached;
    if (macros.empty())
        return reached;

    // The limits header has every macro; its own mentions reach nobody. A macro it defines from a changed
    // one changes too, whichever comes first.
    std::set<std::string> changed = macros, known;
    const auto header = files.find(LIMITS_HEADER);
    const std::string_view limits = header == files.end() ? std::string_view() : std::string_view(header->second);
    for (size_t before = 0; before != changed.size();)
    {
        before = changed.size();
        eachCodeLine(limits, [&](std::string_view line) {
            if (!line.starts_with("#define"))
                return;
            std::vector<std::string> names; // the macro defined, then those in its value
            eachEngineName(line, [&](std::string name) { names.push_back(std::move(name)); });
            if (names.empty())
                return;
            known.insert(names[0]);
            for (size_t i = 1; i < names.size(); i++)
                if (changed.count(names[i]))
                    changed.insert(names[0]);
        });
    }
    bool all = false;
    for (const std::string &m : macros)
        all |= !known.count(m);

    std::map<std::string, std::vector<std::string>> includers;
    std::vector<std::string> next;
    for (const auto &[path, text] : files)
    {
        if (path == LIMITS_HEADER)
            continue;
        const std::string folder = path.substr(0, path.rfind('/') + 1);
        bool uses = all;
        eachCodeLine(text, [&](std::string_view line) {
            if (const std::string included = includedPath(line); !included.empty())
            {
                includers[included].push_back(path);          // from the engine's folder
                includers[folder + included].push_back(path); // or from the file's own
                return; // its comment may name the limits it is for
            }
            eachEngineName(line, [&](const std::string &name) { uses |= changed.count(name) > 0; });
        });
        if (uses && reached.insert(path).second)
            next.push_back(path);
    }
    while (!next.empty())
    {
        const std::string path = next.back();
        next.pop_back();
        if (const auto found = includers.find(path); found != includers.end())
            for (const std::string &includer : found->second)
                if (reached.insert(includer).second)
                    next.push_back(includer);
    }
    return reached;
}
