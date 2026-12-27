#include "duality/asset_pipeline/source_code/doc_extractor.h"

#include "third_party/nlohmann/json.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <map>
#include <regex>
#include <set>
#include <sstream>

namespace {

using Json = nlohmann::ordered_json;

std::string trim(const std::string &s)
{
    size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a])))
        a++;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1])))
        b--;
    return s.substr(a, b - a);
}

// Without the blank lines and spaces around it, but keeping its first line's indentation
// (a doc that starts with an example).
std::string trimBlankLines(const std::string &s)
{
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\n'))
        a++;
    size_t lineStart = a;
    while (lineStart > 0 && s[lineStart - 1] == ' ')
        lineStart--;
    if (a - lineStart >= 4) // an example's indentation (joinDoc)
        a = lineStart;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1])))
        b--;
    return s.substr(a, b - a);
}

bool isIdentChar(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; }


// Splits at commas outside brackets of any kind.
std::vector<std::string> splitTopLevel(const std::string &s)
{
    std::vector<std::string> out;
    int depth = 0;
    std::string part;
    for (char c : s)
    {
        if (c == '(' || c == '<' || c == '{' || c == '[')
            depth++;
        else if (c == ')' || c == '>' || c == '}' || c == ']')
            depth--;
        if (c == ',' && depth == 0)
        {
            out.push_back(trim(part));
            part.clear();
        }
        else
            part += c;
    }
    if (!trim(part).empty())
        out.push_back(trim(part));
    return out;
}

// Removes // comments (not inside strings).
std::string stripLineComments(const std::string &text)
{
    std::string out;
    bool inString = false, inChar = false;
    for (size_t i = 0; i < text.size(); i++)
    {
        const char c = text[i];
        if (!inString && !inChar && c == '/' && i + 1 < text.size() && text[i + 1] == '/')
        {
            while (i < text.size() && text[i] != '\n')
                i++;
            out += '\n';
            continue;
        }
        if (c == '\\' && (inString || inChar) && i + 1 < text.size())
        {
            out += c;
            out += text[++i];
            continue;
        }
        if (c == '"' && !inChar)
            inString = !inString;
        else if (c == '\'' && !inString)
            inChar = !inChar;
        out += c;
    }
    return out;
}

// The code with the insides of string and character literals blanked: a macro's name in a
// string ("DL_TYPE(" written by a generator) isn't a call.
std::string blankLiterals(const std::string &code)
{
    std::string out = code;
    char quote = 0;
    for (size_t i = 0; i < out.size(); i++)
    {
        const char c = code[i];
        if (quote)
        {
            if (c == '\\' && i + 1 < out.size())
            {
                out[i] = ' ';
                if (code[i + 1] != '\n')
                    out[i + 1] = ' ';
                i++;
            }
            else if (c == quote)
                quote = 0;
            else if (c != '\n')
                out[i] = ' ';
        }
        else if (c == '"' || (c == '\'' &&!(i > 0 && std::isxdigit(static_cast<unsigned char>(code[i - 1])))))
            quote = c;
    }
    return out;
}

// The argument list of each `macro(` call in `code` that isn't the macro's own #define.
std::vector<std::string> macroCalls(const std::string &code, const std::string &macro)
{
    std::vector<std::string> out;
    const std::string open = macro + "(";
    for (size_t at = code.find(open); at != std::string::npos; at = code.find(open, at + 1))
    {
        if (at > 0 && isIdentChar(code[at - 1]))
            continue; // part of a longer name
        const size_t lineStart = code.rfind('\n', at) == std::string::npos ? 0 : code.rfind('\n', at) + 1;
        if (trim(code.substr(lineStart, at - lineStart)).rfind("#define", 0) == 0)
            continue;
        int depth = 0;
        size_t i = at + open.size() - 1;
        for (; i < code.size(); i++)
        {
            if (code[i] == '(')
                depth++;
            else if (code[i] == ')' && --depth == 0)
                break;
        }
        if (i < code.size())
            out.push_back(code.substr(at + open.size(), i - at - open.size()));
    }
    return out;
}

// "DL_FIELD(x)" -> ("DL_FIELD", ["x"]).
bool splitCall(const std::string &item, std::string &macro, std::vector<std::string> &args)
{
    const size_t open = item.find('(');
    const size_t close = item.rfind(')');
    if (open == std::string::npos || close == std::string::npos || close < open)
        return false;
    macro = trim(item.substr(0, open));
    args = splitTopLevel(item.substr(open + 1, close - open - 1));
    return true;
}

struct Registration
{
    std::string type, file;
    std::vector<MemberDoc> members;
};

struct EnumRegistration
{
    std::string name, file;
    std::vector<std::string> values;
};

// The reader's declarations by name: a class's or enum's doc, and its members' by C++ identifier.
struct HeaderDocs
{
    std::map<std::string, std::string> classes, enums; // name -> doc
    std::map<std::string, std::map<std::string, const DeclarationDoc *>> members; // scope -> identifier -> the first documented
    std::map<std::string, std::pair<std::string, int>> declared; // class -> file, line (the first seen)
};

std::string joinDoc(const std::vector<std::string> &lines)
{
    // Lines into paragraphs: a blank /// line separates them. A line indented four spaces
    // past the usual one (`///     code`) is an example: its block keeps its line breaks
    // and indentation, each line starting with four spaces.
    std::string out, paragraph, example;
    auto add = [&](std::string &block) {
        if (block.empty())
            return;
        if (!out.empty())
            out += "\n\n";
        out += block;
        block.clear();
    };
    std::string tags; // @ lines: kept apart, one per line, after the text
    for (const std::string &l : lines)
    {
        const std::string t = trim(l);
        if (t.empty())
        {
            add(paragraph);
            add(example);
        }
        else if (l.rfind("     ", 0) == 0)
        {
            add(paragraph);
            std::string code = l.substr(1);
            while (!code.empty() && std::isspace(static_cast<unsigned char>(code.back())))
                code.pop_back();
            example += (example.empty() ? "" : "\n") + code;
        }
        else if (t[0] == '@')
            tags += '\n' + t;
        else
        {
            add(example);
            paragraph += (paragraph.empty() ? "" : " ") + t;
        }
    }
    add(paragraph);
    add(example);
    return out + tags;
}

HeaderDocs indexDeclarations(const std::vector<DeclarationDoc> &declarations)
{
    HeaderDocs out;
    for (const DeclarationDoc &d : declarations)
    {
        // Where a class is declared (an enum of the same name, such as input::Button, isn't
        // the node type Button); the first seen.
        if (d.kind == "class")
        {
            out.declared.emplace(d.name, std::make_pair(d.file, d.line));
            if (!d.text.empty())
                out.classes.emplace(d.name, d.text);
        }
        else if (d.kind == "enum" && !d.text.empty())
            out.enums.emplace(d.name, d.text);
        if (!d.text.empty() && !d.scope.empty())
            out.members[d.scope].emplace(d.name, &d);
    }
    return out;
}

// A page's block: the file's first `///` block, if it holds "@page Name".
bool readPage(const std::string &text, const std::string &path, PageDoc &out)
{
    std::istringstream in(text);
    std::string raw, comment;
    bool inBlock = false;
    while (std::getline(in, raw))
    {
        const std::string line = trim(raw);
        const bool doc = line.rfind("///", 0) == 0 && line.rfind("////", 0) != 0;
        if (doc)
        {
            inBlock = true;
            comment += line + "\n";
        }
        else if (inBlock)
            break;
    }
    std::string name, rest;
    std::istringstream lines(docText(comment));
    std::string line;
    while (std::getline(lines, line))
        if (line.rfind("@page", 0) == 0)
            name = trim(line.substr(5));
        else
            rest += (rest.empty() ? "" : "\n") + line;
    if (name.empty())
        return false;
    out = PageDoc{name, rest, path, {}};
    return true;
}

// A documented declaration as a code member or page entry; its @ lines (hints mean
// nothing outside the inspector) are left out.
CodeDoc codeDoc(const DeclarationDoc &d)
{
    std::string text;
    std::istringstream lines(d.text);
    std::string line;
    while (std::getline(lines, line))
        if (line.empty() || line[0] != '@')
            text += (text.empty() ? std::string() : std::string("\n")) + line;
    return CodeDoc{d.name, d.qualified, d.kind, d.signature, trimBlankLines(text), d.isVirtual, d.isStatic};
}

// An enum entry's values, in declaration order, documented or not.
void addEnumValues(std::vector<CodeDoc> &entries, const std::vector<DeclarationDoc> &declarations)
{
    for (CodeDoc &c : entries)
        if (c.kind == "enum")
            for (const DeclarationDoc &d : declarations)
                if (d.kind == "value" && d.qualified == c.qualified + "::" + d.name)
                    c.values.push_back({d.name, d.text});
}

// A page's class template shown by the name game code uses: with `/// using fx12 = Fixed<12>;`
// documented, `Fixed<Frac>` and `Fixed::` read `fx12` (the first documented alias wins).
void useAliasNames(std::vector<CodeDoc> &entries)
{
    static const std::regex aliasOf(R"(using\s+(\w+)\s*=\s*(\w+)\s*<)");
    std::set<std::string> renamed;
    for (const CodeDoc &a : entries)
    {
        std::smatch m;
        if (a.kind != "alias" || !std::regex_search(a.signature, m, aliasOf))
            continue;
        const std::string alias = m[1], name = m[2];
        if (!renamed.insert(name).second)
            continue;
        const std::regex instance("\\b" + name + "<[^<>]*>"), scope("\\b" + name + "::");
        for (CodeDoc &e : entries)
            if (e.kind != "alias")
            {
                e.name = std::regex_replace(e.name, instance, alias);
                e.signature = std::regex_replace(e.signature, instance, alias);
                e.qualified = std::regex_replace(std::regex_replace(e.qualified, instance, alias), scope, alias + "::");
            }
    }
}

bool readFile(const std::string &path, std::string &out)
{
    std::ifstream in(path, std::ios::binary);
    std::stringstream s;
    s << in.rdbuf();
    out = s.str();
    return bool(in);
}

const DeclarationDoc *lookup(const HeaderDocs &docs, const std::string &scope, const std::string &identifier)
{
    if (auto c = docs.members.find(scope); c != docs.members.end())
        if (auto m = c->second.find(identifier); m != c->second.end())
            return m->second;
    // Declared in a base class: the only class with a documented member of that name.
    const DeclarationDoc *found = nullptr;
    int count = 0;
    for (const auto &[cls, members] : docs.members)
        if (auto m = members.find(identifier); m != members.end())
        {
            found = m->second;
            count++;
        }
    return count == 1 ? found : nullptr;
}

} // namespace

bool parseHint(const std::string &line, std::map<std::string, std::string> &hints, std::string &problem)
{
    std::istringstream in(line.substr(1));
    std::string tag;
    in >> tag;
    std::string rest;
    std::getline(in, rest);
    rest = trim(rest);
    if (tag == "range")
    {
        std::istringstream nums(rest);
        double lo, hi, step = 0;
        if (!(nums >> lo >> hi) || lo >= hi || ((nums >> step) && step <= 0))
        {
            problem = "@range wants MIN MAX [STEP], MIN below MAX: \"" + line + "\"";
            return false;
        }
    }
    else if (tag == "flags")
    {
        if (rest != "layers" && rest != "meshLayers")
        {
            problem = "@flags knows \"layers\" (the project's collision layers) and \"meshLayers\": \"" + line + "\"";
            return false;
        }
    }
    else if (tag == "group")
    {
        if (rest.empty())
        {
            problem = "@group wants a name: \"" + line + "\"";
            return false;
        }
    }
    else if (tag == "multiline" || tag == "screenLayer" || tag == "animation" || tag == "bone" || tag == "story")
    {
        if (!rest.empty())
        {
            problem = "@" + tag + " takes nothing: \"" + line + "\"";
            return false;
        }
    }
    else if (tag == "showIf")
    {
        std::istringstream words(rest);
        std::string property, value;
        if (!(words >> property >> value))
        {
            problem = "@showIf wants PROPERTY VALUE [VALUE ...]: \"" + line + "\"";
            return false;
        }
    }
    else
    {
        problem = "unknown hint @" + tag + " (@range, @flags, @group, @multiline, @screenLayer, @animation, @bone, @story, @showIf)";
        return false;
    }
    hints[tag] = rest;
    return true;
}

std::vector<std::string> findSourceFiles(const std::string &root)
{
    namespace fs = std::filesystem;
    std::vector<std::string> out;
    std::error_code ec;
    if (!fs::is_directory(root, ec))
        return out;
    for (const fs::directory_entry &e : fs::recursive_directory_iterator(root, ec))
    {
        const std::string ext = e.path().extension().string();
        if (e.is_regular_file() && (ext == ".h" || ext == ".cpp"))
            out.push_back(e.path().generic_string());
    }
    std::sort(out.begin(), out.end());
    return out;
}

std::string docText(const std::string &comment)
{
    std::vector<std::string> lines;
    std::istringstream in(comment);
    std::string raw;
    while (std::getline(in, raw))
    {
        std::string t = trim(raw);
        for (const char *marker : {"///<", "///", "//!<", "//!", "/**<", "/**", "*/", "*"})
            if (t.rfind(marker, 0) == 0)
            {
                t.erase(0, std::char_traits<char>::length(marker));
                break;
            }
        if (t.size() >= 2 && t.compare(t.size() - 2, 2, "*/") == 0)
            t.erase(t.size() - 2);
        lines.push_back(t);
    }
    return joinDoc(lines);
}

DocSet extractDocs(const std::vector<std::string> &files, const std::vector<DeclarationDoc> &declarations,
                   std::vector<std::string> &errors)
{
    const HeaderDocs headers = indexDeclarations(declarations);
    std::vector<Registration> registrations;
    std::vector<EnumRegistration> enums;
    DocSet out;
    for (const std::string &path : files)
    {
        std::string text;
        if (!readFile(path, text))
        {
            errors.push_back(path + ": can't read it");
            continue;
        }
        if (PageDoc page; readPage(text, path, page))
            out.pages.push_back(std::move(page));
        const std::string code = blankLiterals(stripLineComments(text));
        for (const std::string &call : macroCalls(code, "DL_TYPE"))
        {
            const std::vector<std::string> items = splitTopLevel(call);
            if (items.empty())
                continue;
            Registration r{trim(items[0]), path, {}};
            for (size_t i = 1; i < items.size(); i++)
            {
                std::string macro;
                std::vector<std::string> args;
                if (!splitCall(items[i], macro, args) || args.empty())
                    continue;
                if (macro == "DL_FIELD" || macro == "DL_ANGLE" || macro == "DL_AUTO_FIELD")
                    r.members.push_back({args[0], "property", args[0], "", {}, "", ""});
                else if ((macro == "DL_ACCESSOR" || macro == "DL_AUTO_ACCESSOR") && args.size() == 3)
                    r.members.push_back({args[0], "property", args[1], "", {}, "", args[2]});
                else if (macro == "DL_SIGNAL")
                    r.members.push_back({args[0], "signal", args[0], "", {}, "", ""});
                else if (macro == "DL_METHOD")
                    r.members.push_back({args[0], "method", args[0], "", {}, "", ""});
            }
            registrations.push_back(std::move(r));
        }
        for (const std::string &call : macroCalls(code, "DL_ENUM"))
        {
            const std::vector<std::string> items = splitTopLevel(call);
            if (items.empty())
                continue;
            EnumRegistration e{trim(items[0]), path, {}};
            for (size_t i = 1; i < items.size(); i++)
            {
                std::string macro;
                std::vector<std::string> args;
                if (splitCall(items[i], macro, args) && macro == "DL_ENUM_VALUE" && args.size() == 2)
                    e.values.push_back(args[1]);
            }
            enums.push_back(std::move(e));
        }
    }

    std::set<std::string> registered;
    for (const Registration &r : registrations)
        registered.insert(r.type);
    for (Registration &r : registrations)
    {
        TypeDoc t{r.type, r.file, "", {}, "", 0, {}};
        if (auto c = headers.classes.find(r.type); c != headers.classes.end())
            t.text = c->second;
        if (auto d = headers.declared.find(r.type); d != headers.declared.end())
        {
            t.declaredIn = d->second.first;
            t.declaredLine = d->second.second;
        }
        std::set<std::string> identifiers;
        for (MemberDoc &m : r.members)
        {
            identifiers.insert(m.identifier);
            if (!m.setter.empty())
                identifiers.insert(m.setter); // shown with its property, never as code
            const DeclarationDoc *d = lookup(headers, r.type, m.identifier);
            m.text = d ? d->text : "";
            m.signature = d ? d->signature : "";
            // The @ lines are hints for the editor, not text.
            std::string text;
            std::istringstream lines(m.text);
            std::string line;
            while (std::getline(lines, line))
                if (!line.empty() && line[0] == '@')
                {
                    std::string problem;
                    if (!parseHint(line, m.hints, problem))
                        errors.push_back(r.file + ": " + r.type + "." + m.name + ": " + problem);
                }
                else
                    text += (text.empty() ? std::string() : std::string("\n")) + line;
            m.text = text;
            t.members.push_back(m);
        }
        // Its other documented public members (code only); a registration's getter is
        // documented above already.
        for (const DeclarationDoc &d : declarations)
            if (d.scope == r.type && d.isPublic && !d.text.empty() && d.kind != "value" &&
                !identifiers.count(d.name))
                t.code.push_back(codeDoc(d));
        out.types.push_back(std::move(t));
    }
    for (EnumRegistration &e : enums)
    {
        EnumDoc d{e.name, e.file, "", {}};
        if (auto c = headers.enums.find(e.name); c != headers.enums.end())
            d.text = c->second;
        for (const std::string &v : e.values)
        {
            std::string text;
            if (auto c = headers.members.find(e.name); c != headers.members.end())
                if (auto m = c->second.find(v); m != c->second.end())
                    text = m->second->text;
            d.values.push_back({v, text});
        }
        out.enums.push_back(std::move(d));
    }
    // A page's entries: its file's documented public declarations, but a registered type's
    // members (on that type's page instead).
    std::set<std::string> pageFiles;
    for (PageDoc &p : out.pages)
    {
        pageFiles.insert(p.file);
        for (const DeclarationDoc &d : declarations)
            if (d.file == p.file && d.isPublic && !d.text.empty() && d.kind != "value" && !registered.count(d.scope))
                p.entries.push_back(codeDoc(d));
        useAliasNames(p.entries);
    }
    // A node header's other documented declarations (a result struct such as
    // KinematicCollision2D, with its fields) are code of the first type declared there.
    std::set<std::string> registeredEnums;
    for (const EnumRegistration &e : enums)
        registeredEnums.insert(e.name);
    std::map<std::string, TypeDoc *> firstTypeIn;
    for (TypeDoc &t : out.types)
        if (!t.declaredIn.empty() && !pageFiles.count(t.declaredIn))
        {
            TypeDoc *&first = firstTypeIn[t.declaredIn];
            if (!first || t.declaredLine < first->declaredLine)
                first = &t;
        }
    for (const DeclarationDoc &d : declarations)
    {
        const auto t = firstTypeIn.find(d.file);
        if (t != firstTypeIn.end() && d.isPublic && !d.text.empty() && d.kind != "value" && !registered.count(d.scope) &&
            !(d.kind == "class" && registered.count(d.name)) && !(d.kind == "enum" && registeredEnums.count(d.name)))
            t->second->code.push_back(codeDoc(d));
    }
    // Enums show their values.
    for (TypeDoc &t : out.types)
        addEnumValues(t.code, declarations);
    for (PageDoc &p : out.pages)
        addEnumValues(p.entries, declarations);
    std::sort(out.types.begin(), out.types.end(), [](const TypeDoc &a, const TypeDoc &b) { return a.name < b.name; });
    std::sort(out.enums.begin(), out.enums.end(), [](const EnumDoc &a, const EnumDoc &b) { return a.name < b.name; });
    std::sort(out.pages.begin(), out.pages.end(), [](const PageDoc &a, const PageDoc &b) { return a.name < b.name; });
    return out;
}

std::string docSummary(const std::string &text)
{
    const std::string paragraph = text.substr(0, text.find("\n\n"));
    for (size_t i = 0; i + 1 < paragraph.size(); i++)
        if (paragraph[i] == '.' && paragraph[i + 1] == ' ')
        {
            // Not an abbreviation's dot ("e.g. 2026", "i.e. "): its word has a dot inside.
            size_t start = i;
            while (start > 0 && paragraph[start - 1] != ' ')
                start--;
            if (paragraph.find('.', start) < i)
                continue;
            return paragraph.substr(0, i + 1);
        }
    return paragraph;
}

std::string docDetails(const std::string &text)
{
    const std::string summary = docSummary(text);
    return trimBlankLines(text.substr(summary.size()));
}

std::vector<std::string> undocumented(const DocSet &docs, const std::string &pathPrefix)
{
    std::vector<std::string> out;
    for (const TypeDoc &t : docs.types)
    {
        if (t.registeredIn.rfind(pathPrefix, 0) != 0)
            continue;
        if (t.text.empty())
            out.push_back(t.name);
        for (const MemberDoc &m : t.members)
            if (m.text.empty())
                out.push_back(t.name + "." + m.name);
    }
    for (const EnumDoc &e : docs.enums)
    {
        if (e.registeredIn.rfind(pathPrefix, 0) != 0)
            continue;
        if (e.text.empty())
            out.push_back(e.name);
        for (const auto &[value, text] : e.values)
            if (text.empty())
                out.push_back(e.name + "." + value);
    }
    return out;
}

namespace {

Json codeJson(const CodeDoc &c)
{
    Json j{{"name", c.name},           {"qualified", c.qualified},          {"kind", c.kind},
           {"signature", c.signature}, {"summary", docSummary(c.text)}, {"details", docDetails(c.text)}};
    if (c.isVirtual)
        j["virtual"] = true;
    if (c.isStatic)
        j["static"] = true;
    if (!c.values.empty())
    {
        j["values"] = Json::array();
        for (const auto &[value, text] : c.values)
            j["values"].push_back({{"name", value}, {"summary", docSummary(text)}});
    }
    return j;
}

} // namespace

std::string docsJson(const DocSet &docs)
{
    Json out;
    out["types"] = Json::array();
    for (const TypeDoc &t : docs.types)
    {
        Json type{{"name", t.name}, {"summary", docSummary(t.text)}, {"details", docDetails(t.text)}};
        if (!t.declaredIn.empty())
        {
            type["file"] = t.declaredIn;
            type["line"] = t.declaredLine;
        }
        type["members"] = Json::array();
        for (const MemberDoc &m : t.members)
        {
            Json member{{"name", m.name}, {"kind", m.kind}, {"summary", docSummary(m.text)}, {"details", docDetails(m.text)}};
            if (!m.hints.empty())
            {
                Json hints = Json::object();
                for (const auto &[tag, value] : m.hints)
                    if (tag == "range")
                    {
                        std::istringstream nums(value);
                        Json range = Json::array();
                        double v;
                        while (nums >> v)
                            range.push_back(v);
                        hints["range"] = range;
                    }
                    else if (tag == "multiline")
                        hints["multiline"] = true;
                    else if (tag == "screenLayer")
                        hints["screenLayer"] = true;
                    else if (tag == "animation")
                        hints["animation"] = true;
                    else if (tag == "bone")
                        hints["bone"] = true;
                    else if (tag == "story")
                        hints["story"] = true;
                    else if (tag == "showIf")
                    {
                        std::istringstream words(value);
                        std::string property, v;
                        words >> property;
                        Json values = Json::array();
                        while (words >> v)
                            values.push_back(v);
                        hints["showIf"] = {{"property", property}, {"values", values}};
                    }
                    else
                        hints[tag] = value;
                member["hints"] = hints;
            }
            if (!m.signature.empty())
                member["signature"] = m.signature;
            if (!m.setter.empty())
                member["setter"] = m.setter;
            type["members"].push_back(member);
        }
        type["code"] = Json::array();
        for (const CodeDoc &c : t.code)
            type["code"].push_back(codeJson(c));
        out["types"].push_back(type);
    }
    out["enums"] = Json::array();
    for (const EnumDoc &e : docs.enums)
    {
        Json en{{"name", e.name}, {"summary", docSummary(e.text)}, {"details", docDetails(e.text)}};
        en["values"] = Json::array();
        for (const auto &[value, text] : e.values)
            en["values"].push_back({{"name", value}, {"summary", docSummary(text)}, {"details", docDetails(text)}});
        out["enums"].push_back(en);
    }
    out["pages"] = Json::array();
    for (const PageDoc &p : docs.pages)
    {
        Json page{{"name", p.name}, {"summary", docSummary(p.text)}, {"details", docDetails(p.text)}, {"file", p.file}};
        page["entries"] = Json::array();
        for (const CodeDoc &c : p.entries)
            page["entries"].push_back(codeJson(c));
        out["pages"].push_back(page);
    }
    return out.dump(2) + "\n";
}
