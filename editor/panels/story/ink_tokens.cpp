#include "editor/panels/story/ink_tokens.h"

#include <cctype>

namespace {

bool isNameChar(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '.'; }

bool startsWithWord(const std::string &line, size_t at, const char *word)
{
    const std::string w = word;
    return line.compare(at, w.size(), w) == 0 && (at + w.size() == line.size() || line[at + w.size()] == ' ');
}

class Cutter
{
public:
    // Adds [begin, end) as `kind`, joined to the token before when it is the same kind.
    void add(InkTokenKind kind, size_t begin, size_t end)
    {
        if (begin >= end)
            return;
        if (!out_.empty() && out_.back().kind == kind && out_.back().end == begin)
            out_.back().end = end;
        else
            out_.push_back({kind, begin, end});
    }
    std::vector<InkToken> take() { return std::move(out_); }

private:
    std::vector<InkToken> out_;
};

} // namespace

std::vector<InkToken> inkTokens(const std::string &line, bool &inBlockComment)
{
    Cutter cut;
    const size_t n = line.size();
    size_t i = 0;

    if (inBlockComment)
    {
        const size_t close = line.find("*/");
        if (close == std::string::npos)
        {
            cut.add(InkTokenKind::Comment, 0, n);
            return cut.take();
        }
        cut.add(InkTokenKind::Comment, 0, close + 2);
        inBlockComment = false;
        i = close + 2;
    }

    // What the line is, from its first non-space characters.
    size_t first = i;
    while (first < n && (line[first] == ' ' || line[first] == '\t'))
        first++;
    cut.add(InkTokenKind::Text, i, first);
    i = first;
    InkTokenKind whole = InkTokenKind::Text; // the kind of the line's plain characters
    bool choiceLine = false;
    if (line.compare(i, 1, "=") == 0)
        whole = InkTokenKind::Header;
    else if (line.compare(i, 1, "~") == 0)
        whole = InkTokenKind::Logic;
    else
        for (const char *word : {"VAR", "CONST", "LIST", "INCLUDE", "EXTERNAL", "temp"})
            if (startsWithWord(line, i, word))
                whole = InkTokenKind::Logic;
    if (whole == InkTokenKind::Text)
    {
        // * + - marks (not a "->"), with spaces between, then an optional (label).
        size_t j = i;
        while (j < n && (line[j] == '*' || line[j] == '+' || line[j] == ' ' || line[j] == '\t' ||
                         (line[j] == '-' && (j + 1 >= n || line[j + 1] != '>'))))
        {
            choiceLine = choiceLine || line[j] == '*' || line[j] == '+';
            j++;
        }
        if (j > i && j < n && line[j] == '(')
        {
            const size_t close = line.find(')', j);
            if (close != std::string::npos)
                j = close + 1;
        }
        cut.add(InkTokenKind::Choice, i, j);
        i = j;
    }

    int braces = 0;
    while (i < n)
    {
        const char c = line[i];
        const char next = i + 1 < n ? line[i + 1] : 0;
        if (c == '\\' && i + 1 < n) // an escaped character is text
        {
            cut.add(braces ? InkTokenKind::Logic : whole, i, i + 2);
            i += 2;
        }
        else if (c == '/' && next == '/')
        {
            cut.add(InkTokenKind::Comment, i, n);
            break;
        }
        else if (c == '/' && next == '*')
        {
            const size_t close = line.find("*/", i + 2);
            if (close == std::string::npos)
            {
                cut.add(InkTokenKind::Comment, i, n);
                inBlockComment = true;
                break;
            }
            cut.add(InkTokenKind::Comment, i, close + 2);
            i = close + 2;
        }
        else if ((c == '-' && next == '>') || (c == '<' && next == '-'))
        {
            size_t j = i + 2;
            if (line.compare(j, 2, "->") == 0) // ->-> returns from a tunnel
                j += 2;
            while (j < n && line[j] == ' ')
                j++;
            while (j < n && isNameChar(line[j]))
                j++;
            cut.add(InkTokenKind::Divert, i, j);
            i = j;
        }
        else if (c == '<' && next == '>')
        {
            cut.add(InkTokenKind::Divert, i, i + 2);
            i += 2;
        }
        else if (c == '{')
        {
            braces++;
            cut.add(InkTokenKind::Logic, i, i + 1);
            i++;
        }
        else if (c == '}' && braces)
        {
            braces--;
            cut.add(InkTokenKind::Logic, i, i + 1);
            i++;
        }
        else if (braces)
        {
            cut.add(InkTokenKind::Logic, i, i + 1);
            i++;
        }
        else if (c == '#' && whole != InkTokenKind::Logic)
        {
            size_t j = i + 1;
            while (j < n && line[j] != '#' && line.compare(j, 2, "//") != 0)
                j++;
            cut.add(InkTokenKind::Tag, i, j);
            i = j;
        }
        else if (c == '[' && choiceLine)
        {
            cut.add(InkTokenKind::Choice, i, i + 1);
            i++;
        }
        else if (c == ']' && choiceLine)
        {
            cut.add(InkTokenKind::Choice, i, i + 1);
            i++;
        }
        else if (c == '[' && whole == InkTokenKind::Text)
        {
            const size_t close = line.find(']', i);
            const size_t j = close == std::string::npos ? n : close + 1;
            cut.add(InkTokenKind::Markup, i, j);
            i = j;
        }
        else
        {
            cut.add(whole, i, i + 1);
            i++;
        }
    }
    return cut.take();
}
