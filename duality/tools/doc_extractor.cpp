#include "duality/tools/doc_extractor.h"

#include "third_party/nlohmann/json.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <map>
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

bool isIdentChar(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; }

// The last identifier in `s` (skipping anything after it that isn't one).
std::string lastIdentifier(const std::string &s)
{
    int end = int(s.size());
    while (end > 0 && !isIdentChar(s[size_t(end - 1)]))
        end--;
    int start = end;
    while (start > 0 && isIdentChar(s[size_t(start - 1)]))
        start--;
    return s.substr(size_t(start), size_t(end - start));
}

std::string firstIdentifier(const std::string &s)
{
    size_t a = 0;
    while (a < s.size() && !isIdentChar(s[a]))
        a++;
    size_t b = a;
    while (b < s.size() && isIdentChar(s[b]))
        b++;
    return s.substr(a, b - a);
}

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

// Docs found in headers: a class's, and its members' by C++ identifier.
struct HeaderDocs
{
    std::map<std::string, std::string> classes;                       // class or enum -> doc
    std::map<std::string, std::map<std::string, std::string>> members; // class or enum -> identifier -> doc
    std::map<std::string, std::pair<std::string, int>> declared;       // class -> file, line (the first seen)
};

std::string joinDoc(const std::vector<std::string> &lines)
{
    // Lines into paragraphs: a blank /// line separates them.
    std::string out, paragraph;
    auto flush = [&] {
        if (paragraph.empty())
            return;
        if (!out.empty())
            out += "\n\n";
        out += paragraph;
        paragraph.clear();
    };
    std::string tags; // @ lines: kept apart, one per line, after the text
    for (const std::string &l : lines)
    {
        const std::string t = trim(l);
        if (t.empty())
            flush();
        else if (t[0] == '@')
            tags += '\n' + t;
        else
            paragraph += (paragraph.empty() ? "" : " ") + t;
    }
    flush();
    return out + tags;
}

void readHeaderDocs(const std::string &text, const std::string &path, HeaderDocs &out)
{
    struct Scope
    {
        std::string name;
        int depth; // the brace depth inside its body
        bool isEnum;
    };
    std::vector<Scope> scopes;
    std::vector<std::string> pending;
    std::string pendingScope; // a class or enum seen, whose '{' hasn't come yet
    bool pendingIsEnum = false;
    int depth = 0;

    std::istringstream in(text);
    std::string raw;
    int lineNumber = 0;
    while (std::getline(in, raw))
    {
        lineNumber++;
        const std::string line = trim(raw);
        if (line.rfind("///", 0) == 0 && line.rfind("////", 0) != 0 && line.rfind("///<", 0) != 0)
        {
            std::string t = line.substr(3);
            if (!t.empty() && t[0] == ' ')
                t.erase(0, 1);
            pending.push_back(t);
            continue;
        }
        if (line.empty())
        {
            pending.clear();
            continue;
        }
        if (line.rfind("//", 0) == 0 || line[0] == '#')
            continue; // ordinary comments and the preprocessor neither use nor drop a doc

        // A trailing ///< on a code line, and the code without comments.
        std::string trailing;
        if (const size_t t = raw.find("///<"); t != std::string::npos)
        {
            trailing = trim(raw.substr(t + 4));
        }
        std::string code = raw;
        if (const size_t c = code.find("//"); c != std::string::npos)
            code = code.substr(0, c);
        code = trim(code);

        const std::string doc = !pending.empty() ? joinDoc(pending) : trailing;
        pending.clear();
        const Scope *scope = scopes.empty() ? nullptr : &scopes.back();
        const bool directlyInside = scope && depth == scope->depth;

        // A class, struct or enum (not a forward declaration).
        std::string first = firstIdentifier(code);
        std::string rest = code.substr(code.find(first) + first.size());
        if (first == "enum" && firstIdentifier(rest) == "class")
            rest = rest.substr(rest.find("class") + 5);
        if ((first == "class" || first == "struct" || first == "enum") && code.back() != ';')
        {
            const std::string name = firstIdentifier(rest);
            if (!name.empty())
            {
                if (!doc.empty())
                    out.classes[name] = doc;
                // Where a class is declared (an enum of the same name, such as input::Button, isn't
                // the node type Button).
                if (first != "enum")
                    out.declared.emplace(name, std::make_pair(path, lineNumber)); // keeps the first
                pendingScope = name;
                pendingIsEnum = first == "enum";
            }
        }
        else if (directlyInside && !doc.empty())
        {
            std::vector<std::string> names;
            if (scope->isEnum)
                for (const std::string &part : splitTopLevel(code))
                    names.push_back(firstIdentifier(part));
            else
            {
                const size_t paren = code.find('('), equals = code.find('=');
                if (paren != std::string::npos && (equals == std::string::npos || paren < equals) &&
                    code.find("operator") == std::string::npos)
                    names.push_back(lastIdentifier(code.substr(0, paren))); // a function
                else
                {
                    std::string decl = code.substr(0, code.find(';'));
                    for (std::string part : splitTopLevel(decl)) // fields, maybe several
                    {
                        for (const char cut : {'=', '{', '['})
                            if (const size_t at = part.find(cut); at != std::string::npos)
                                part = part.substr(0, at);
                        names.push_back(lastIdentifier(part));
                    }
                }
            }
            for (const std::string &n : names)
                if (!n.empty())
                    out.members[scope->name][n] = doc;
        }

        for (char c : code)
            if (c == '{')
            {
                depth++;
                if (!pendingScope.empty())
                {
                    scopes.push_back({pendingScope, depth, pendingIsEnum});
                    pendingScope.clear();
                }
            }
            else if (c == '}')
            {
                if (!scopes.empty() && scopes.back().depth == depth)
                    scopes.pop_back();
                depth--;
            }
        if (code.back() == ';' && code.find('{') == std::string::npos)
            pendingScope.clear(); // a declaration that ended without a body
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

std::string lookup(const HeaderDocs &docs, const std::string &scope, const std::string &identifier)
{
    if (auto c = docs.members.find(scope); c != docs.members.end())
        if (auto m = c->second.find(identifier); m != c->second.end())
            return m->second;
    // Declared in a base class: the only class with a documented member of that name.
    std::string found;
    int count = 0;
    for (const auto &[cls, members] : docs.members)
        if (auto m = members.find(identifier); m != members.end())
        {
            found = m->second;
            count++;
        }
    return count == 1 ? found : "";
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
        if (rest != "layers")
        {
            problem = "@flags knows only \"layers\" (the project's collision layers): \"" + line + "\"";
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
    else if (tag == "multiline" || tag == "screenLayer")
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
        problem = "unknown hint @" + tag + " (@range, @flags, @group, @multiline, @screenLayer, @showIf)";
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

DocSet extractDocs(const std::vector<std::string> &files, std::vector<std::string> &errors)
{
    HeaderDocs headers;
    std::vector<Registration> registrations;
    std::vector<EnumRegistration> enums;
    for (const std::string &path : files)
    {
        std::string text;
        if (!readFile(path, text))
        {
            errors.push_back(path + ": can't read it");
            continue;
        }
        readHeaderDocs(text, path, headers); // a game may declare its classes in a .cpp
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
                    r.members.push_back({args[0], "property", args[0], "", {}});
                else if ((macro == "DL_ACCESSOR" || macro == "DL_AUTO_ACCESSOR") && args.size() == 3)
                    r.members.push_back({args[0], "property", args[1], "", {}});
                else if (macro == "DL_SIGNAL")
                    r.members.push_back({args[0], "signal", args[0], "", {}});
                else if (macro == "DL_METHOD")
                    r.members.push_back({args[0], "method", args[0], "", {}});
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

    DocSet out;
    for (Registration &r : registrations)
    {
        TypeDoc t{r.type, r.file, "", {}, "", 0};
        if (auto c = headers.classes.find(r.type); c != headers.classes.end())
            t.text = c->second;
        if (auto d = headers.declared.find(r.type); d != headers.declared.end())
        {
            t.declaredIn = d->second.first;
            t.declaredLine = d->second.second;
        }
        for (MemberDoc &m : r.members)
        {
            m.text = lookup(headers, r.type, m.identifier);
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
        out.types.push_back(std::move(t));
    }
    for (EnumRegistration &e : enums)
    {
        EnumDoc d{e.name, e.file, "", {}};
        if (auto c = headers.classes.find(e.name); c != headers.classes.end())
            d.text = c->second;
        for (const std::string &v : e.values)
        {
            std::string text;
            if (auto c = headers.members.find(e.name); c != headers.members.end())
                if (auto m = c->second.find(v); m != c->second.end())
                    text = m->second;
            d.values.push_back({v, text});
        }
        out.enums.push_back(std::move(d));
    }
    std::sort(out.types.begin(), out.types.end(), [](const TypeDoc &a, const TypeDoc &b) { return a.name < b.name; });
    std::sort(out.enums.begin(), out.enums.end(), [](const EnumDoc &a, const EnumDoc &b) { return a.name < b.name; });
    return out;
}

std::string docSummary(const std::string &text)
{
    const std::string paragraph = text.substr(0, text.find("\n\n"));
    for (size_t i = 0; i + 1 < paragraph.size(); i++)
        if (paragraph[i] == '.' && paragraph[i + 1] == ' ')
            return paragraph.substr(0, i + 1);
    return paragraph;
}

std::string docDetails(const std::string &text)
{
    const std::string summary = docSummary(text);
    return trim(text.substr(summary.size()));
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
            type["members"].push_back(member);
        }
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
    return out.dump(2) + "\n";
}
