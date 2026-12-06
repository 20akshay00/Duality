#include "editor/canvas/source_tab/json_tokens.h"

#include <cctype>

std::vector<JsonToken> jsonTokens(const std::string &line)
{
    std::vector<JsonToken> out;
    const size_t n = line.size();
    size_t i = 0;
    auto add = [&](JsonTokenKind kind, size_t begin, size_t end) {
        // Neighbouring spaces become one token.
        if (kind == JsonTokenKind::Space && !out.empty() && out.back().kind == kind && out.back().end == begin)
            out.back().end = end;
        else
            out.push_back({kind, begin, end});
    };
    while (i < n)
    {
        const char c = line[i];
        if (c == '/' && i + 1 < n && line[i + 1] == '/')
        {
            add(JsonTokenKind::Comment, i, n);
            break;
        }
        if (c == '"')
        {
            size_t j = i + 1;
            while (j < n && line[j] != '"')
                j += line[j] == '\\' ? 2 : 1; // an escaped quote doesn't end it
            j = j < n ? j + 1 : n;
            // A key if the next thing after spaces is ':'.
            size_t k = j;
            while (k < n && (line[k] == ' ' || line[k] == '\t'))
                k++;
            add(k < n && line[k] == ':' ? JsonTokenKind::Key : JsonTokenKind::String, i, j);
            i = j;
            continue;
        }
        if (c == '-' || std::isdigit(static_cast<unsigned char>(c)))
        {
            size_t j = i + 1;
            while (j < n && (std::isdigit(static_cast<unsigned char>(line[j])) || line[j] == '.' || line[j] == 'e' ||
                             line[j] == 'E' || line[j] == '+' || line[j] == '-'))
                j++;
            add(JsonTokenKind::Number, i, j);
            i = j;
            continue;
        }
        if (std::isalpha(static_cast<unsigned char>(c)))
        {
            size_t j = i;
            while (j < n && std::isalpha(static_cast<unsigned char>(line[j])))
                j++;
            const std::string word = line.substr(i, j - i);
            add(word == "true" || word == "false" || word == "null" ? JsonTokenKind::Literal : JsonTokenKind::Space, i, j);
            i = j;
            continue;
        }
        if (c == '{' || c == '}' || c == '[' || c == ']' || c == ':' || c == ',')
        {
            add(JsonTokenKind::Punctuation, i, i + 1);
            i++;
            continue;
        }
        add(JsonTokenKind::Space, i, i + 1);
        i++;
    }
    return out;
}
