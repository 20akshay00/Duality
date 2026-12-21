#include "duality/asset_pipeline/stories/story_sources.h"

#include "duality/asset_pipeline/project/utf8_path.h"
#include "duality/asset_pipeline/tables/data_table_file.h"

#include <cctype>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <system_error>

namespace fs = std::filesystem;

namespace {

struct ItemFunction
{
    const char *name, *declaration;
};

// LoadedStory::bindItemFunctions binds these names, with these arguments.
constexpr ItemFunction ITEM_FUNCTIONS[] = {
    {"has_item", "EXTERNAL has_item(item)"},
    {"item_count", "EXTERNAL item_count(item)"},
    {"give_item", "EXTERNAL give_item(item, count)"},
    {"take_item", "EXTERNAL take_item(item, count)"},
};

// The text's lines with comments blanked out (`//` to the line's end, `/* */` across lines), so a
// commented-out call isn't checked. `openComment` tells if the text ends inside a `/*`.
std::vector<std::string> codeLines(const std::string &text, bool *openComment = nullptr)
{
    std::vector<std::string> lines;
    std::istringstream in(text);
    bool inBlock = false;
    for (std::string line; std::getline(in, line);)
    {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        std::string code;
        for (size_t i = 0; i < line.size(); i++)
        {
            if (inBlock)
            {
                if (line.compare(i, 2, "*/") == 0)
                {
                    inBlock = false;
                    i++;
                }
                continue;
            }
            if (line.compare(i, 2, "//") == 0)
                break;
            if (line.compare(i, 2, "/*") == 0)
            {
                inBlock = true;
                i++;
                continue;
            }
            code += line[i];
        }
        lines.push_back(code);
    }
    if (openComment)
        *openComment = inBlock;
    return lines;
}

std::string trimmed(const std::string &s)
{
    size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a])))
        a++;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1])))
        b--;
    return s.substr(a, b - a);
}

// The rest of the line after `keyword` and a space, if the line starts with it; else "".
std::string afterKeyword(const std::string &line, const char *keyword)
{
    const std::string t = trimmed(line);
    const size_t n = std::string(keyword).size();
    if (t.compare(0, n, keyword) != 0 || t.size() <= n || !std::isspace(static_cast<unsigned char>(t[n])))
        return "";
    return trimmed(t.substr(n));
}

bool isNameChar(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; }

bool readText(const fs::path &path, std::string &out)
{
    std::ifstream in(path, std::ios::binary);
    if (!in)
        return false;
    std::ostringstream s;
    s << in.rdbuf();
    out = s.str();
    return true;
}

} // namespace

std::string StorySourceProblem::text() const
{
    return "ERROR: '" + file + "' line " + std::to_string(line) + ": " + message;
}

const std::vector<std::string> &itemFunctionNames()
{
    static const std::vector<std::string> names = [] {
        std::vector<std::string> v;
        for (const ItemFunction &f : ITEM_FUNCTIONS)
            v.push_back(f.name);
        return v;
    }();
    return names;
}

std::vector<std::string> inkIncludes(const std::string &text)
{
    std::vector<std::string> out;
    for (const std::string &line : codeLines(text))
        if (std::string path = afterKeyword(line, "INCLUDE"); !path.empty())
            out.push_back(path);
    return out;
}

std::set<std::string> inkExternals(const std::string &text)
{
    std::set<std::string> out;
    for (const std::string &line : codeLines(text))
    {
        const std::string rest = afterKeyword(line, "EXTERNAL");
        size_t n = 0;
        while (n < rest.size() && isNameChar(rest[n]))
            n++;
        if (n > 0)
            out.insert(rest.substr(0, n));
    }
    return out;
}

std::vector<InkItemCall> inkItemCalls(const std::string &text)
{
    std::vector<InkItemCall> out;
    const std::vector<std::string> lines = codeLines(text);
    for (size_t l = 0; l < lines.size(); l++)
    {
        const std::string &code = lines[l];
        for (const ItemFunction &f : ITEM_FUNCTIONS)
        {
            const std::string name = f.name;
            for (size_t at = code.find(name); at != std::string::npos; at = code.find(name, at + 1))
            {
                if (at > 0 && isNameChar(code[at - 1]))
                    continue; // part of a longer name
                size_t i = at + name.size();
                while (i < code.size() && code[i] == ' ')
                    i++;
                if (i >= code.size() || code[i] != '(')
                    continue;
                i++;
                while (i < code.size() && code[i] == ' ')
                    i++;
                if (i >= code.size() || code[i] != '"')
                    continue; // a name built at run time: checked when it runs
                const size_t close = code.find('"', i + 1);
                if (close == std::string::npos)
                    continue;
                out.push_back({int(l) + 1, name, code.substr(i + 1, close - i - 1)});
            }
        }
    }
    return out;
}

std::string withItemExternals(const std::string &text, const std::set<std::string> &declared)
{
    std::string added;
    for (const ItemFunction &f : ITEM_FUNCTIONS)
        if (!declared.count(f.name))
            added += std::string(f.declaration) + "\n";
    if (added.empty())
        return text;
    bool openComment = false;
    codeLines(text, &openComment);
    std::string out = text;
    if (!out.empty() && out.back() != '\n')
        out += "\n";
    if (openComment) // a /* left open would swallow the declarations
        out += "*/\n";
    return out + "// Added by the build: the engine's item functions (DialogueRunner::useItemBag).\n" + added;
}

std::vector<StorySourceProblem> prepareStorySources(const std::string &dialogueDir, const std::string &outDir,
                                                    const std::string &itemsPath)
{
    std::vector<StorySourceProblem> problems;
    std::error_code ec;
    const fs::path in = utf8Path(dialogueDir), out = utf8Path(outDir);
    fs::remove_all(out, ec);
    fs::create_directories(out, ec);
    if (!fs::is_directory(in, ec))
        return problems;

    // Every .ink file's text, by its path relative to dialogue/ ('/' separators).
    std::map<std::string, std::string> files;
    for (fs::recursive_directory_iterator it(in, ec), end; !ec && it != end; it.increment(ec))
        if (it->is_regular_file(ec) && it->path().extension() == ".ink")
        {
            std::string text;
            const std::u8string relative = fs::relative(it->path(), in, ec).generic_u8string();
            if (readText(it->path(), text))
                files[std::string(relative.begin(), relative.end())] = text;
        }

    std::set<std::string> itemIds;
    std::string itemsText;
    if (!itemsPath.empty() && readText(utf8Path(itemsPath), itemsText))
    {
        DataTableFile table;
        std::vector<std::string> errors; // the tables run reports them
        readDataTableFile(itemsText, table, errors);
        for (const DataRow &item : table.rows)
            itemIds.insert(item.id);
    }

    for (const auto &[path, text] : files)
    {
        for (const InkItemCall &call : inkItemCalls(text))
            if (!itemIds.count(call.item))
                problems.push_back({path, call.line,
                                    call.function + "(\"" + call.item + "\"): data/items.json has no item '" + call.item + "'"});

        std::string written = text;
        if (path.find('/') == std::string::npos) // a story, not a part: gather what it and its parts declare
        {
            std::set<std::string> declared, seen{path};
            std::vector<std::string> pending = inkIncludes(text);
            declared = inkExternals(text);
            while (!pending.empty())
            {
                const std::string part = pending.back();
                pending.pop_back();
                const auto found = files.find(part);
                if (!seen.insert(part).second || found == files.end())
                    continue; // inklecate reports a missing include itself
                for (const std::string &name : inkExternals(found->second))
                    declared.insert(name);
                for (const std::string &next : inkIncludes(found->second))
                    pending.push_back(next);
            }
            written = withItemExternals(text, declared);
        }
        const fs::path target = out / utf8Path(path);
        fs::create_directories(target.parent_path(), ec);
        std::ofstream file(target, std::ios::binary);
        file << written;
    }
    return problems;
}
