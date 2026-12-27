#include "editor/project/game_folder/material_text.h"

#include "duality/asset_pipeline/scenes/scene_file.h" // compactJson

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <vector>

namespace {

// Where a member of the outer object is in the text.
struct MemberSpan
{
    std::string key;
    size_t keyStart, valueStart, valueEnd;
    size_t comma; // the one after it, or npos
};

// Past spaces and comments (// and /* */), from `at`.
size_t skipBlank(const std::string &s, size_t at)
{
    while (at < s.size())
    {
        if (std::isspace(uint8_t(s[at])))
            at++;
        else if (s.compare(at, 2, "//") == 0)
            at = std::min(s.find('\n', at), s.size());
        else if (s.compare(at, 2, "/*") == 0)
        {
            const size_t end = s.find("*/", at + 2);
            at = end == std::string::npos ? s.size() : end + 2;
        }
        else
            break;
    }
    return at;
}

// Past the string whose opening quote is at `at`.
size_t skipString(const std::string &s, size_t at)
{
    for (at++; at < s.size() && s[at] != '"'; at++)
        if (s[at] == '\\')
            at++;
    return std::min(at + 1, s.size());
}

// Past the value starting at `at`: up to the comma or bracket that ends it, without the blank before that.
size_t skipValue(const std::string &s, size_t at)
{
    int depth = 0;
    size_t end = at;
    while ((at = skipBlank(s, at)) < s.size())
    {
        const char c = s[at];
        if (depth == 0 && (c == ',' || c == '}' || c == ']'))
            break;
        if (c == '{' || c == '[')
            depth++;
        else if (c == '}' || c == ']')
            depth--;
        at = end = c == '"' ? skipString(s, at) : at + 1;
    }
    return end;
}

std::vector<MemberSpan> membersOf(const std::string &s, size_t open)
{
    std::vector<MemberSpan> members;
    size_t at = skipBlank(s, open + 1);
    while (at < s.size() && s[at] == '"')
    {
        MemberSpan m{};
        m.keyStart = at;
        at = skipString(s, at);
        m.key = nlohmann::json::parse(s.substr(m.keyStart, at - m.keyStart)).get<std::string>();
        m.valueStart = skipBlank(s, skipBlank(s, at) + 1); // past the colon
        m.valueEnd = skipValue(s, m.valueStart);
        at = skipBlank(s, m.valueEnd);
        m.comma = at < s.size() && s[at] == ',' ? at : std::string::npos;
        members.push_back(m);
        if (m.comma == std::string::npos)
            break;
        at = skipBlank(s, at + 1);
    }
    return members;
}

bool isGap(char c) { return c == ' ' || c == '\t' || c == '\r'; }

std::string added(const std::string &s, size_t open, const std::vector<MemberSpan> &members, const std::string &member)
{
    if (members.empty())
    {
        const size_t close = skipBlank(s, open + 1);
        const std::string inside = s.substr(open + 1, close - open - 1); // blank, or comments: they stay
        const bool comments = inside.find('/') != std::string::npos;
        return s.substr(0, open + 1) + (comments ? inside.substr(0, inside.find_last_not_of(" \t\r\n") + 1) : "") +
               "\n  " + member + "\n" + s.substr(close);
    }
    const MemberSpan &first = members.front(), &last = members.back();
    const size_t line = s.rfind('\n', first.keyStart);
    const std::string indent = line == std::string::npos ? "" : s.substr(line + 1, first.keyStart - line - 1);
    if (line == std::string::npos || line < open || indent.find_first_not_of(" \t") != std::string::npos)
        return s.substr(0, last.valueEnd) + ", " + member + s.substr(last.valueEnd); // all on one line
    // On a line of its own, below a comment that follows the last value on its line.
    size_t at = last.valueEnd;
    while (at < s.size() && isGap(s[at]))
        at++;
    at = s.compare(at, 2, "//") == 0 ? std::min(s.find('\n', at), s.size()) : last.valueEnd;
    return s.substr(0, last.valueEnd) + "," + s.substr(last.valueEnd, at - last.valueEnd) + "\n" + indent + member +
           s.substr(at);
}

std::string removed(std::string s, const std::vector<MemberSpan> &members, size_t index)
{
    const MemberSpan &m = members[index];
    size_t from = m.keyStart, to = m.valueEnd;
    if (m.comma != std::string::npos)
        to = m.comma + 1;
    while (to < s.size() && isGap(s[to]))
        to++;
    // Its line goes with it when nothing else is on it.
    size_t lineStart = from;
    while (lineStart > 0 && isGap(s[lineStart - 1]))
        lineStart--;
    if (lineStart > 0 && s[lineStart - 1] == '\n' && to < s.size() && s[to] == '\n')
    {
        from = lineStart;
        to++;
    }
    s.erase(from, to - from);
    if (m.comma == std::string::npos && index > 0)
        s.erase(members[index - 1].comma, 1); // the new last one has none after it
    return s;
}

} // namespace

std::optional<std::string> withMaterialValue(const std::string &text, const std::string &key,
                                             const nlohmann::ordered_json &value)
{
    const auto doc = nlohmann::json::parse(text, nullptr, false, true);
    if (doc.is_discarded() || !doc.is_object())
        return std::nullopt;
    const size_t open = skipBlank(text, text.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0);
    const std::vector<MemberSpan> members = membersOf(text, open);
    for (size_t i = members.size(); i-- > 0;) // the last one of a repeated key is the one read
        if (members[i].key == key)
        {
            if (value.is_null())
                return removed(text, members, i);
            return text.substr(0, members[i].valueStart) + compactJson(value) + text.substr(members[i].valueEnd);
        }
    if (value.is_null())
        return text;
    return added(text, open, members, nlohmann::json(key).dump() + ": " + compactJson(value));
}
