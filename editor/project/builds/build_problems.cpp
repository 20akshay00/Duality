#include "editor/project/builds/build_problems.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>

namespace {

bool allDigits(const std::string &s)
{
    return !s.empty() && std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isdigit(c); });
}

// "path:12:5" -> path, 12, 5; "path:12" -> path, 12; "path" -> path. A Windows drive's
// colon ("C:/x.h:3") stays in the path: only trailing numbers are taken off.
void splitLocation(std::string where, BuildProblem &p)
{
    std::vector<int> numbers;
    for (int i = 0; i < 2; i++)
    {
        const size_t colon = where.rfind(':');
        if (colon == std::string::npos || !allDigits(where.substr(colon + 1)))
            break;
        numbers.insert(numbers.begin(), std::stoi(where.substr(colon + 1)));
        where.erase(colon);
    }
    // Normalised: a header reached through a generated file reads as its own path
    // ("build/gen/source/../../../source/coin.h" -> "source/coin.h").
    const std::u8string normal =
        std::filesystem::path(std::u8string(where.begin(), where.end())).lexically_normal().generic_u8string();
    p.file = std::string(normal.begin(), normal.end());
    if (!numbers.empty())
        p.line = numbers[0];
    if (numbers.size() > 1)
        p.column = numbers[1];
}

// A tool's name rather than a file ("dlscene", "make", "ld.exe").
bool isToolName(const std::string &where)
{
    return where.find('/') == std::string::npos && where.find('\\') == std::string::npos &&
           where.find('.') == std::string::npos;
}

} // namespace

std::optional<BuildProblem> parseBuildProblem(const std::string &rawLine)
{
    std::string line = rawLine;
    while (!line.empty() && (line.back() == '\r' || line.back() == ' '))
        line.pop_back();
    size_t start = 0;
    while (start < line.size() && line[start] == ' ')
        ++start;
    line.erase(0, start);
    if (line.rfind("make", 0) == 0 || line.rfind("In file included from", 0) == 0)
        return std::nullopt;

    // inklecate's shape: ERROR: 'dialogue/intro.ink' line 5: Divert target not found: '-> nope'
    for (const char *kind : {"ERROR: '", "WARNING: '"})
    {
        const size_t kindSize = std::string(kind).size();
        if (line.rfind(kind, 0) != 0)
            continue;
        const size_t close = line.find("' line ", kindSize);
        const size_t colon = close == std::string::npos ? close : line.find(": ", close);
        if (colon == std::string::npos)
            break;
        BuildProblem p;
        p.error = kind[0] == 'E';
        p.file = line.substr(kindSize, close - kindSize);
        p.line = std::atoi(line.c_str() + close + 7);
        p.message = line.substr(colon + 2);
        return p;
    }

    struct Marker
    {
        const char *text;
        bool error;
    };
    for (const Marker m : {Marker{": fatal error: ", true}, Marker{": error: ", true}, Marker{": warning: ", false}})
    {
        const size_t at = line.find(m.text);
        if (at == std::string::npos || at == 0)
            continue;
        BuildProblem p;
        p.error = m.error;
        p.message = line.substr(at + std::string(m.text).size());
        const std::string where = line.substr(0, at);
        if (isToolName(where))
            p.message = where + ": " + p.message; // no file: the tool says it
        else
            splitLocation(where, p);
        return p;
    }
    return std::nullopt;
}

std::vector<BuildProblem> parseBuildProblems(const std::string &output)
{
    std::vector<BuildProblem> problems;
    size_t from = 0;
    while (from < output.size())
    {
        size_t end = output.find('\n', from);
        if (end == std::string::npos)
            end = output.size();
        if (std::optional<BuildProblem> p = parseBuildProblem(output.substr(from, end - from)))
        {
            const bool seen = std::any_of(problems.begin(), problems.end(), [&](const BuildProblem &q) {
                return q.file == p->file && q.line == p->line && q.column == p->column && q.message == p->message;
            });
            if (!seen)
                problems.push_back(std::move(*p));
        }
        from = end + 1;
    }
    return problems;
}

std::string buildProblemPath(const std::string &projectFolder, const BuildProblem &p)
{
    if (p.file.empty())
        return "";
    namespace fs = std::filesystem;
    const fs::path file(std::u8string(p.file.begin(), p.file.end()));
    const fs::path folder(std::u8string(projectFolder.begin(), projectFolder.end()));
    const std::u8string whole = (file.is_absolute() ? file : folder / file).lexically_normal().generic_u8string();
    return std::string(whole.begin(), whole.end());
}
