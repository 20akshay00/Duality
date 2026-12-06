#include "duality/asset_pipeline/source_code/script_scanner.h"

#include <cctype>
#include <map>
#include <regex>

namespace {

bool isIdentStart(char c) { return std::isalpha(static_cast<unsigned char>(c)) || c == '_'; }
bool isIdentChar(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; }
bool isIdentifier(const std::string &s) { return !s.empty() && isIdentStart(s[0]); }

// The text with comments, string and character literals and preprocessor lines replaced
// by spaces (newlines kept, so lines still count).
std::string codeOnly(const std::string &text)
{
    std::string out = text;
    const size_t n = text.size();
    auto blank = [&](size_t from, size_t to) {
        for (size_t k = from; k < to && k < n; k++)
            if (out[k] != '\n')
                out[k] = ' ';
    };
    bool lineStart = true;
    size_t i = 0;
    while (i < n)
    {
        const char c = text[i];
        if (c == '\n')
        {
            lineStart = true;
            i++;
            continue;
        }
        if (lineStart && c == '#')
        {
            // A preprocessor line, with its continuations.
            size_t j = i;
            while (j < n && text[j] != '\n')
                j += text[j] == '\\' && j + 1 < n ? 2 : 1;
            blank(i, j);
            i = j;
            continue;
        }
        if (c != ' ' && c != '\t' && c != '\r')
            lineStart = false;
        if (c == '/' && i + 1 < n && text[i + 1] == '/')
        {
            size_t j = i;
            while (j < n && text[j] != '\n')
                j++;
            blank(i, j);
            i = j;
            continue;
        }
        if (c == '/' && i + 1 < n && text[i + 1] == '*')
        {
            const size_t end = text.find("*/", i + 2);
            const size_t j = end == std::string::npos ? n : end + 2;
            blank(i, j);
            i = j;
            continue;
        }
        if (c == 'R' && i + 1 < n && text[i + 1] == '"' && (i == 0 || !isIdentChar(text[i - 1])))
        {
            // A raw string: R"delim( ... )delim"
            const size_t open = text.find('(', i + 2);
            if (open != std::string::npos)
            {
                const std::string close = ")" + text.substr(i + 2, open - i - 2) + "\"";
                const size_t end = text.find(close, open + 1);
                const size_t j = end == std::string::npos ? n : end + close.size();
                blank(i, j);
                i = j;
                continue;
            }
        }
        if (c == '"' || (c == '\'' && !(i > 0 && std::isxdigit(static_cast<unsigned char>(text[i - 1])))))
        {
            // A string or character literal (not a digit separator: 1'000).
            size_t j = i + 1;
            while (j < n && text[j] != c && text[j] != '\n')
                j += text[j] == '\\' ? 2 : 1;
            j = std::min(n, j + 1);
            blank(i, j);
            i = j;
            continue;
        }
        i++;
    }
    return out;
}

struct Token
{
    std::string text;
    int line = 0;
};

std::vector<Token> tokenize(const std::string &code)
{
    std::vector<Token> out;
    int line = 1;
    const size_t n = code.size();
    size_t i = 0;
    while (i < n)
    {
        const char c = code[i];
        if (c == '\n')
        {
            line++;
            i++;
        }
        else if (std::isspace(static_cast<unsigned char>(c)))
            i++;
        else if (isIdentChar(c))
        {
            // Identifiers and numbers (a number's letters and dots stay with it).
            size_t j = i;
            while (j < n && (isIdentChar(code[j]) || (std::isdigit(static_cast<unsigned char>(code[i])) && code[j] == '.')))
                j++;
            out.push_back({code.substr(i, j - i), line});
            i = j;
        }
        else if (c == ':' && i + 1 < n && code[i + 1] == ':')
        {
            out.push_back({"::", line});
            i += 2;
        }
        else
        {
            out.push_back({std::string(1, c), line});
            i++;
        }
    }
    return out;
}

// The index of the token closing the bracket at `open` ('(' '[' '{'), or tokens.size().
size_t matching(const std::vector<Token> &t, size_t open)
{
    const std::string o = t[open].text;
    const std::string c = o == "(" ? ")" : o == "[" ? "]" : "}";
    int depth = 0;
    for (size_t i = open; i < t.size(); i++)
    {
        if (t[i].text == o)
            depth++;
        else if (t[i].text == c && --depth == 0)
            return i;
    }
    return t.size();
}

bool isOpen(const std::string &s) { return s == "(" || s == "[" || s == "{"; }

// One declaration in a class body, brace groups of initializers kept as a "{}" token and
// function bodies dropped.
struct Declaration
{
    std::vector<Token> tokens;
    bool function = false;
};

// Reads the declaration starting at i; returns the index after it.
size_t readDeclaration(const std::vector<Token> &t, size_t i, size_t end, Declaration &d)
{
    bool sawEquals = false;
    int angle = 0;
    while (i < end)
    {
        const std::string &s = t[i].text;
        if (s == ";")
            return i + 1;
        if (s == "=" && angle == 0)
            sawEquals = true;
        else if (s == "<" && !sawEquals)
            angle++;
        else if (s == ">" && !sawEquals && angle > 0)
            angle--;
        if (s == "(" || s == "[")
        {
            if (s == "(" && !sawEquals && angle == 0)
                d.function = true;
            const size_t close = std::min(matching(t, i), end - 1);
            d.tokens.insert(d.tokens.end(), t.begin() + long(i), t.begin() + long(close) + 1);
            i = close + 1;
            continue;
        }
        if (s == ":" && d.function)
        {
            // A constructor's initializer list: name(...) or name{...}, separated by commas.
            i++;
            while (i < end)
            {
                while (i < end && !isOpen(t[i].text))
                    i++;
                if (i >= end)
                    return end;
                i = matching(t, i) + 1;
                if (i < end && t[i].text == ",")
                    i++;
                else
                    break;
            }
            continue; // at the body's '{'
        }
        if (s == "{")
        {
            const size_t close = std::min(matching(t, i), end - 1);
            if (d.function)
            {
                // The body: the declaration ends with it (a ';' after it is allowed).
                i = close + 1;
                return i < end && t[i].text == ";" ? i + 1 : i;
            }
            d.tokens.push_back({"{}", t[i].line}); // a brace initializer
            i = close + 1;
            continue;
        }
        d.tokens.push_back(t[i]);
        i++;
    }
    return end;
}

// Splits a field declaration's tokens at the commas between declarators.
std::vector<std::vector<Token>> declarators(const std::vector<Token> &tokens)
{
    std::vector<std::vector<Token>> out(1);
    int angle = 0, depth = 0;
    bool init = false;
    for (const Token &tok : tokens)
    {
        const std::string &s = tok.text;
        if (s == "(" || s == "[")
            depth++;
        else if (s == ")" || s == "]")
            depth--;
        else if (s == "=" && depth == 0 && angle == 0)
            init = true;
        else if (s == "<" && !init)
            angle++;
        else if (s == ">" && !init && angle > 0)
            angle--;
        else if (s == "," && depth == 0 && (angle == 0 || init))
        {
            out.emplace_back();
            init = false;
            angle = 0;
            continue;
        }
        out.back().push_back(tok);
    }
    return out;
}

// The declared name in a declarator (the identifier before its initializer).
std::string declaratorName(const std::vector<Token> &d)
{
    std::string name;
    for (const Token &tok : d)
    {
        if (tok.text == "=" || tok.text == "{}")
            break;
        if (isIdentifier(tok.text))
            name = tok.text;
    }
    return name;
}

struct FunctionShape
{
    std::string name;
    bool returnsVoid = false;
    bool hasReturn = false;
    bool isConst = false;
    bool overrides = false; // override or final
    bool special = false;   // constructor, destructor, operator
    int params = 0;
};

FunctionShape functionShape(const std::vector<Token> &d, const std::string &className)
{
    FunctionShape f;
    size_t open = 0;
    int angle = 0;
    for (size_t i = 0; i < d.size(); i++)
    {
        if (d[i].text == "<")
            angle++;
        else if (d[i].text == ">" && angle > 0)
            angle--;
        else if (d[i].text == "(" && angle == 0)
        {
            open = i;
            break;
        }
    }
    for (const Token &tok : d)
        if (tok.text == "operator")
            f.special = true;
    if (open == 0)
    {
        f.special = true;
        return f;
    }
    f.name = d[open - 1].text;
    if (f.name == className || (open >= 2 && d[open - 2].text == "~"))
        f.special = true;
    // The return type: what comes before the name, without specifiers.
    std::vector<std::string> ret;
    for (size_t i = 0; i + 1 < open; i++)
    {
        const std::string &s = d[i].text;
        if (s != "inline" && s != "virtual" && s != "explicit" && s != "constexpr" && s != "[" && s != "]" &&
            s != "nodiscard" && s != "maybe_unused")
            ret.push_back(s);
    }
    f.hasReturn = !ret.empty();
    f.returnsVoid = ret.size() == 1 && ret[0] == "void";
    // The parameters: the commas at the top level of the parentheses.
    int depth = 0;
    size_t close = open;
    int commas = 0;
    std::vector<std::string> inside;
    for (size_t i = open; i < d.size(); i++)
    {
        const std::string &s = d[i].text;
        if (s == "(" || s == "[" || s == "<")
            depth++;
        else if ((s == ")" || s == "]" || s == ">") && --depth == 0)
        {
            close = i;
            break;
        }
        if (i > open)
        {
            inside.push_back(s);
            commas += depth == 1 && s == ",";
        }
    }
    f.params = inside.empty() || (inside.size() == 1 && inside[0] == "void") ? 0 : commas + 1;
    for (size_t i = close + 1; i < d.size(); i++)
    {
        const std::string &s = d[i].text;
        if (s == "const")
            f.isConst = true;
        else if (s == "override" || s == "final")
            f.overrides = true;
    }
    return f;
}

std::string upperFirst(std::string s)
{
    if (!s.empty())
        s[0] = char(std::toupper(static_cast<unsigned char>(s[0])));
    return s;
}

// The members of a script class: tokens strictly between its braces.
std::vector<ScriptMember> scanBody(const std::vector<Token> &t, size_t begin, size_t end, bool isStruct,
                                   const std::string &className)
{
    struct Candidate
    {
        ScriptMember member;
        int params = 0;
    };
    std::vector<Candidate> fields; // in order: fields, signals, methods, getters (as Accessor, no setter yet)
    std::map<std::string, int> functionCount;
    bool isPublic = isStruct;
    size_t i = begin;
    while (i < end)
    {
        const std::string &s = t[i].text;
        if ((s == "public" || s == "private" || s == "protected") && i + 1 < end && t[i + 1].text == ":")
        {
            isPublic = s == "public";
            i += 2;
            continue;
        }
        if (s == "DL_NODE" && i + 1 < end && t[i + 1].text == "(")
        {
            i = matching(t, i + 1) + 1;
            if (i < end && t[i].text == ";")
                i++;
            isPublic = false; // DL_NODE ends with private:
            continue;
        }
        if (s == ";")
        {
            i++;
            continue;
        }
        Declaration d;
        i = readDeclaration(t, i, end, d);
        if (d.tokens.empty())
            continue;
        const std::string &first = d.tokens[0].text;
        if (d.function)
        {
            const FunctionShape f = functionShape(d.tokens, className);
            if (!f.name.empty())
                functionCount[f.name]++;
        }
        static const std::set<std::string> SKIP = {"template", "friend", "using",  "typedef", "static_assert",
                                                   "class",    "struct", "enum",   "union",   "static",
                                                   "constexpr", "consteval", "typename"};
        if (!isPublic || SKIP.count(first) || first.rfind("DL_", 0) == 0)
            continue;
        if (d.function)
        {
            const FunctionShape f = functionShape(d.tokens, className);
            if (f.special || f.overrides || f.name.empty())
                continue;
            if (f.returnsVoid)
                fields.push_back({{ScriptMember::Kind::Method, f.name, ""}, f.params});
            else if (f.hasReturn && f.params == 0 && f.isConst)
                fields.push_back({{ScriptMember::Kind::Accessor, f.name, ""}, 0});
            continue;
        }
        // References, arrays and function pointers: not properties (looked for outside
        // template arguments, before the initializer: Signal<Player &> is fine).
        bool skip = false;
        int angle = 0;
        for (const Token &tok : d.tokens)
        {
            if (tok.text == "=" || tok.text == "{}")
                break;
            angle += tok.text == "<" ? 1 : tok.text == ">" && angle > 0 ? -1 : 0;
            skip = skip || (angle == 0 && (tok.text == "&" || tok.text == "[" || tok.text == "("));
        }
        if (skip)
            continue; // references, arrays, function pointers
        const std::vector<std::vector<Token>> parts = declarators(d.tokens);
        const bool isSignal = parts[0].size() >= 2 && parts[0][0].text == "Signal" && parts[0][1].text == "<";
        for (const std::vector<Token> &part : parts)
        {
            const std::string name = declaratorName(part);
            if (!name.empty())
                fields.push_back({{isSignal ? ScriptMember::Kind::Signal : ScriptMember::Kind::Field, name, ""}, 0});
        }
    }

    // Overloads can't be named by &Class::name: none of them is listed. A getter needs its
    // setter (setName, one parameter), which then isn't a method of its own.
    std::vector<ScriptMember> out;
    std::set<std::string> setters;
    for (const Candidate &c : fields)
        if (c.member.kind == ScriptMember::Kind::Accessor && functionCount[c.member.name] == 1)
            for (const Candidate &m : fields)
                if (m.member.kind == ScriptMember::Kind::Method && m.member.name == "set" + upperFirst(c.member.name) &&
                    m.params == 1 && functionCount[m.member.name] == 1)
                    setters.insert(m.member.name);
    for (const Candidate &c : fields)
    {
        ScriptMember m = c.member;
        if (m.kind == ScriptMember::Kind::Method && (functionCount[m.name] != 1 || setters.count(m.name)))
            continue;
        if (m.kind == ScriptMember::Kind::Accessor)
        {
            const std::string setter = "set" + upperFirst(m.name);
            if (functionCount[m.name] != 1 || !setters.count(setter))
                continue;
            m.setter = setter;
        }
        out.push_back(m);
    }
    return out;
}

} // namespace

ScriptScan scanScripts(const std::string &text)
{
    ScriptScan scan;
    const std::vector<Token> t = tokenize(codeOnly(text));
    std::vector<bool> scopes; // the open braces outside classes: true for a namespace
    bool pendingNamespace = false;
    size_t i = 0;
    while (i < t.size())
    {
        const std::string &s = t[i].text;
        if (s == "namespace")
            pendingNamespace = true;
        else if (s == ";")
            pendingNamespace = false;
        else if (s == "{")
        {
            scopes.push_back(pendingNamespace);
            pendingNamespace = false;
        }
        else if (s == "}")
        {
            if (!scopes.empty())
                scopes.pop_back();
        }
        else if ((s == "class" || s == "struct") && !(i > 0 && t[i - 1].text == "enum"))
        {
            // class [attributes] NAME [final] [: bases] { ... }
            size_t j = i + 1;
            while (j < t.size() && t[j].text == "[")
                j = matching(t, j) + 1;
            if (j < t.size() && t[j].text == "alignas" && j + 1 < t.size())
                j = matching(t, j + 1) + 1;
            if (j >= t.size() || !isIdentifier(t[j].text))
            {
                i++;
                continue;
            }
            const std::string name = t[j].text;
            const int line = t[i].line;
            size_t k = j + 1;
            std::string base;
            while (k < t.size() && t[k].text != "{" && t[k].text != ";")
            {
                if (t[k].text == ":" && base.empty())
                {
                    size_t b = k + 1;
                    while (b < t.size() && (t[b].text == "public" || t[b].text == "protected" ||
                                            t[b].text == "private" || t[b].text == "virtual"))
                        b++;
                    int angle = 0;
                    for (; b < t.size() && t[b].text != "{" && !(t[b].text == "," && angle == 0); b++)
                    {
                        angle += t[b].text == "<" ? 1 : t[b].text == ">" ? -1 : 0;
                        base += t[b].text;
                    }
                    k = b;
                    continue;
                }
                k++;
            }
            if (k >= t.size() || t[k].text != "{")
            {
                i = k; // a forward declaration (or a variable of class type)
                continue;
            }
            const size_t close = matching(t, k);
            bool hasNode = false;
            int depth = 0;
            for (size_t b = k + 1; b < close; b++)
            {
                depth += t[b].text == "{" ? 1 : t[b].text == "}" ? -1 : 0;
                hasNode = hasNode || (depth == 0 && t[b].text == "DL_NODE");
            }
            if (hasNode)
            {
                bool inNamespace = false, inOther = false;
                for (bool ns : scopes)
                    (ns ? inNamespace : inOther) = true;
                if (inOther)
                {
                    // Nested in a class or a function: not a script.
                }
                else if (inNamespace)
                    scan.warnings.push_back(std::to_string(line) + ": " + name +
                                            " is inside a namespace: register it with DL_TYPE yourself");
                else
                    scan.classes.push_back({name, base, line, scanBody(t, k + 1, close, s == "struct", name)});
            }
            i = close + 1;
            continue;
        }
        i++;
    }
    return scan;
}

std::set<std::string> handRegisteredTypes(const std::string &text)
{
    std::set<std::string> out;
    const std::string code = codeOnly(text);
    static const std::regex DL_TYPE_CALL(R"(\bDL_TYPE\s*\(\s*([A-Za-z_]\w*))");
    for (std::sregex_iterator it(code.begin(), code.end(), DL_TYPE_CALL), end; it != end; ++it)
        out.insert((*it)[1].str());
    return out;
}

std::string scriptRegistration(const std::vector<ScriptClass> &classes, const std::string &includePath,
                               const std::set<std::string> &skip)
{
    std::string body;
    for (const ScriptClass &c : classes)
    {
        if (skip.count(c.name))
            continue;
        body += "DL_TYPE(" + c.name;
        for (const ScriptMember &m : c.members)
        {
            body += ",\n        ";
            switch (m.kind)
            {
            case ScriptMember::Kind::Field: body += "DL_AUTO_FIELD(" + m.name + ")"; break;
            case ScriptMember::Kind::Signal: body += "DL_SIGNAL(" + m.name + ")"; break;
            case ScriptMember::Kind::Method: body += "DL_METHOD(" + m.name + ")"; break;
            case ScriptMember::Kind::Accessor:
                body += "DL_AUTO_ACCESSOR(" + m.name + ", " + m.name + ", " + m.setter + ")";
                break;
            }
        }
        body += ");\n";
    }
    if (body.empty())
        return "";
    return "// Written by dlscript from " + includePath +
           ": the registration of its scripts (their DL_TYPE).\n"
           "// Don't edit: it's written again when the header changes.\n\n"
           "#include \"" + includePath + "\"\n"
           "#include \"duality/nodes/object/node_ref.h\"\n\n" +
           body;
}
