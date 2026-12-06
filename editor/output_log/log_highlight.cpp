#include "editor/output_log/log_highlight.h"

namespace {

bool isSpace(char c) { return c == ' ' || c == '\t'; }
bool isDigit(char c) { return c >= '0' && c <= '9'; }
bool isUpper(char c) { return c >= 'A' && c <= 'Z'; }
bool isLetter(char c) { return isUpper(c) || (c >= 'a' && c <= 'z'); }
bool isWordChar(char c) { return isLetter(c) || isDigit(c) || c == '_'; }

void add(std::vector<LogSpan> &spans, size_t begin, size_t end, LogPart part)
{
    if (begin >= end)
        return;
    if (part == LogPart::Plain && !spans.empty() && spans.back().part == LogPart::Plain && spans.back().end == begin)
        spans.back().end = end;
    else
        spans.push_back({begin, end, part});
}

// A path: a '/' or '\', or a name with an extension ("cave.h", not "e.g" or "0.5").
bool looksLikePath(const std::string &s, size_t begin, size_t end)
{
    bool letter = false;
    for (size_t i = begin; i < end; i++)
    {
        if (s[i] == '/' || s[i] == '\\')
            return end - begin > 1;
        letter |= isLetter(s[i]);
    }
    const size_t dot = s.rfind('.', end - 1);
    if (!letter || dot == std::string::npos || dot < begin + 2 || dot + 1 >= end || !isLetter(s[dot + 1]))
        return false;
    for (size_t i = dot + 1; i < end; i++)
        if (!isWordChar(s[i]))
            return false;
    return end - dot - 1 <= 5;
}

} // namespace

std::vector<LogSpan> highlightLogLine(const std::string &line)
{
    std::vector<LogSpan> spans;
    const size_t n = line.size();
    size_t p = 0;
    while (p < n && isSpace(line[p]))
        p++;
    add(spans, 0, p, LogPart::Plain);

    // A build step ("  CXX     file"): an upper-case word after the indent.
    size_t w = p;
    while (w < n && (isUpper(line[w]) || isDigit(line[w])))
        w++;
    if (p > 0 && w - p >= 2 && (w == n || isSpace(line[w])))
    {
        add(spans, p, w, LogPart::BuildStep);
        p = w;
    }
    // A prefix ("Play: ..."): one capitalised word and a colon, at the very start.
    else if (p == 0 && n > 0 && isUpper(line[0]))
    {
        size_t e = 1;
        while (e < n && isLetter(line[e]))
            e++;
        if (e < n && line[e] == ':' && (e + 1 == n || isSpace(line[e + 1])) && e <= 16)
        {
            add(spans, 0, e + 1, LogPart::Prefix);
            p = e + 1;
        }
    }

    while (p < n)
    {
        const char c = line[p];
        const bool tokenStart = p == 0 || isSpace(line[p - 1]) || line[p - 1] == '(' || line[p - 1] == '[';
        if (isSpace(c) || c == '(' || c == '[')
        {
            add(spans, p, p + 1, LogPart::Plain);
            p++;
            continue;
        }
        // A quoted name: from a quote at a word's start to the same quote before a non-word character.
        if ((c == '\'' || c == '"') && tokenStart)
        {
            const size_t q = line.find(c, p + 1);
            if (q != std::string::npos && q > p + 1 && (q + 1 == n || !isWordChar(line[q + 1])))
            {
                add(spans, p, q + 1, LogPart::Name);
                p = q + 1;
                continue;
            }
        }
        // A word: a location, or plain.
        size_t e = p;
        while (e < n && !isSpace(line[e]) && line[e] != ',' && line[e] != ')' && line[e] != '\'' && line[e] != '"')
            e++;
        if (e == p) // a lone ',' ')' or quote
            e = p + 1;
        if (tokenStart)
        {
            size_t end = e;
            while (end > p && (line[end - 1] == '.' || line[end - 1] == ':'))
                end--;
            // The path ends at the first ':' (past a drive's, "C:\")...
            size_t pathEnd = p;
            while (pathEnd < end && !(line[pathEnd] == ':' && !(pathEnd == p + 1 && pathEnd + 1 < end &&
                                                               (line[pathEnd + 1] == '\\' || line[pathEnd + 1] == '/'))))
                pathEnd++;
            if (looksLikePath(line, p, pathEnd))
            {
                // ... then :line and :column.
                size_t q = pathEnd;
                for (int k = 0; k < 2 && q + 1 < end && line[q] == ':' && isDigit(line[q + 1]); k++)
                {
                    q++;
                    while (q < end && isDigit(line[q]))
                        q++;
                }
                add(spans, p, q, LogPart::Location);
                p = q;
                continue;
            }
        }
        add(spans, p, e, LogPart::Plain);
        p = e;
    }
    if (spans.empty())
        add(spans, 0, n, LogPart::Plain);
    return spans;
}
