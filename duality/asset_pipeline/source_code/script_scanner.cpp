#include "duality/asset_pipeline/source_code/script_scanner.h"

#include <algorithm>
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
    bool isStatic = false;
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
    {
        if (tok.text == "operator")
            f.special = true;
        if (tok.text == "static")
            f.isStatic = true;
    }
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
            s != "nodiscard" && s != "maybe_unused" && s != "static")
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

std::string lowerFirst(std::string s)
{
    if (!s.empty())
        s[0] = char(std::tolower(static_cast<unsigned char>(s[0])));
    return s;
}

std::string at(int line) { return std::to_string(line) + ": "; }

// A StateMachine<...> member declaration (tokens of one field declaration), checked and recorded.
void readStateMachine(const std::vector<Token> &d, ScriptClass &c, std::vector<std::string> &errors)
{
    size_t i = d[0].text == "::" ? 1 : 0;
    const int line = d[i].line;
    const size_t open = i + 1;
    // The template arguments, split at the commas outside nested brackets.
    std::vector<std::string> args(1);
    int depth = 0;
    size_t k = open;
    for (; k < d.size(); k++)
    {
        const std::string &s = d[k].text;
        if (s == "<" || s == "(")
            depth++;
        if ((s == ">" || s == ")") && --depth == 0)
            break;
        if (k == open)
            continue;
        if (s == "," && depth == 1)
            args.emplace_back();
        else
            args.back() += s;
    }
    std::string member;
    bool initializer = false;
    for (size_t j = k + 1; j < d.size(); j++)
    {
        if (d[j].text == "=" || d[j].text == "{}")
            initializer = true;
        else if (member.empty() && isIdentifier(d[j].text))
            member = d[j].text;
    }
    const std::string what = c.name + "::" + (member.empty() ? "(a StateMachine)" : member) + ": ";
    if (args.size() < 2 || args.size() > 3)
    {
        errors.push_back(at(line) + "error: " + what + "write StateMachine<" + c.name +
                         ", YourStateEnum> (or StateMachine<" + c.name + ", YourStateEnum, STACK_DEPTH>)");
        return;
    }
    if (args[0] != c.name)
    {
        errors.push_back(at(line) + "error: " + what + "the first argument must be the class itself: StateMachine<" +
                         c.name + ", " + args[1] + ">, not " + args[0]);
        return;
    }
    if (!isIdentifier(args[1]) || args[1].find("::") != std::string::npos)
    {
        errors.push_back(at(line) + "error: " + what + "the state enum must be a plain name, declared at file scope "
                         "in this header (" + args[1] + " is not): its values name the state methods");
        return;
    }
    if (initializer)
    {
        errors.push_back(at(line) + "error: " + what + "a StateMachine takes no initializer: dlscript builds its "
                         "table from the methods named after the values of " + args[1] +
                         " (for a state Chase: chaseEnter, chaseProcess and chaseExit)");
        return;
    }
    c.machines.push_back({member, args[1], line, {}});
}

// The members of a script class: tokens strictly between its braces.
std::vector<ScriptMember> scanBody(const std::vector<Token> &t, size_t begin, size_t end, bool isStruct,
                                   ScriptClass &c, std::vector<std::string> &errors)
{
    const std::string &className = c.name;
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
            if (!f.name.empty() && !f.special)
                c.functions.push_back({f.name, d.tokens[0].line, f.params, f.returnsVoid, f.isConst, f.isStatic,
                                       f.overrides});
        }
        else
        {
            const size_t n = first == "::" ? 1 : 0;
            if (d.tokens.size() > n + 1 && d.tokens[n].text == "StateMachine" && d.tokens[n + 1].text == "<")
                readStateMachine(d.tokens, c, errors);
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

std::string lowered(const std::string &s)
{
    std::string out;
    for (char ch : s)
        if (ch != '_')
            out += char(std::tolower(static_cast<unsigned char>(ch)));
    return out;
}

int editDistance(const std::string &a, const std::string &b)
{
    std::vector<int> row(b.size() + 1);
    for (size_t j = 0; j <= b.size(); j++)
        row[j] = int(j);
    for (size_t i = 1; i <= a.size(); i++)
    {
        int diagonal = row[0];
        row[0] = int(i);
        for (size_t j = 1; j <= b.size(); j++)
        {
            const int above = row[j];
            row[j] = std::min({row[j] + 1, row[j - 1] + 1, diagonal + (a[i - 1] == b[j - 1] ? 0 : 1)});
            diagonal = above;
        }
    }
    return row[b.size()];
}

const char *const STATE_PARTS[] = {"Enter", "Process", "Exit"};

// Words people use for a state's enter, frame and exit code in other engines and patterns.
bool soundsLikeAStatePart(const std::string &word)
{
    static const std::set<std::string> OTHER_NAMES = {
        "update", "tick",  "step",     "physics", "physicsprocess", "frame", "loop",  "run",
        "begin",  "start", "started",  "entered", "enters",         "init",  "ready", "end",
        "ended",  "leave", "left",     "exited",  "exits",          "stop",  "finish", "finished",
        "done"};
    const std::string w = lowered(word);
    return OTHER_NAMES.count(w) || editDistance(w, "enter") <= 2 || editDistance(w, "process") <= 2 ||
           editDistance(w, "exit") <= 1;
}

const ScriptEnum *findEnum(const ScriptScan &scan, const std::string &name)
{
    for (const ScriptEnum &e : scan.enums)
        if (e.name == name)
            return &e;
    return nullptr;
}

std::string joined(const std::vector<std::string> &names)
{
    std::string out;
    for (size_t i = 0; i < names.size(); i++)
        out += (i == 0 ? "" : i + 1 == names.size() ? " and " : ", ") + names[i];
    return out;
}

// Fills each machine's states with the methods named after them, and reports names that look
// meant as state methods but don't fit the rule (core/state_machine.h, "The naming rule").
void findStateMethods(ScriptScan &scan)
{
    for (ScriptClass &c : scan.classes)
    {
        if (c.machines.empty())
            continue;
        std::map<std::string, std::string> stateOf; // a state method -> "brain's EnemyState::Chase"
        std::set<std::string> wrongShape;
        std::set<std::string> reportedEnums; // enums a misnamed method was reported for
        std::vector<std::pair<const ScriptStateMachine *, const ScriptEnum *>> withoutMethods;
        std::vector<const ScriptEnum *> enums;
        for (ScriptStateMachine &m : c.machines)
        {
            const std::string what = c.name + "::" + m.member;
            const ScriptEnum *e = findEnum(scan, m.stateEnum);
            if (!e)
            {
                scan.errors.push_back(at(m.line) + "error: " + what + ": dlscript can't find the enum " + m.stateEnum +
                                      " in this header. Declare it here, at file scope (enum class " + m.stateEnum +
                                      " { ... };): the state methods are named after its values");
                continue;
            }
            if (e->values.empty())
            {
                scan.errors.push_back(at(m.line) + "error: " + what + ": the enum " + m.stateEnum + " has no values");
                continue;
            }
            enums.push_back(e);
            int found = 0;
            for (const std::string &v : e->values)
            {
                ScriptStateMachine::State st{v, "", "", ""};
                std::string *slots[] = {&st.enter, &st.process, &st.exit};
                for (int p = 0; p < 3; p++)
                {
                    const std::string want = lowerFirst(v) + STATE_PARTS[p];
                    const ScriptFunction *good = nullptr, *bad = nullptr;
                    for (const ScriptFunction &f : c.functions)
                        if (f.name == want)
                            (f.params == 0 && f.returnsVoid && !f.isConst && !f.isStatic ? good : bad) = &f;
                    if (!good && bad)
                    {
                        reportedEnums.insert(m.stateEnum);
                        if (wrongShape.insert(want).second)
                            scan.errors.push_back(at(bad->line) + "error: " + c.name + "::" + want + " is the " +
                                                  STATE_PARTS[p] + " method of the state " + m.stateEnum + "::" + v +
                                                  " (" + what + "), so it must be `void " + want +
                                                  "()`: no arguments, returning void, neither static nor const");
                        continue;
                    }
                    if (!good)
                        continue;
                    *slots[p] = want;
                    found++;
                    const std::string owner = m.member + "'s " + m.stateEnum + "::" + v;
                    auto [it, added] = stateOf.emplace(want, owner);
                    if (!added && it->second.find("'s " + m.stateEnum + "::") == std::string::npos)
                        scan.warnings.push_back(at(good->line) + "warning: " + c.name + "::" + want +
                                                " runs for two machines' states, " + it->second + " and " + owner +
                                                ": rename one enum's value if that isn't meant");
                }
                m.states.push_back(st);
            }
            if (found == 0)
                withoutMethods.emplace_back(&m, e);
        }

        // Methods that look meant as state methods but aren't.
        for (const ScriptFunction &f : c.functions)
        {
            if (stateOf.count(f.name) || wrongShape.count(f.name))
                continue;
            bool reported = false;
            for (size_t m = 0; m < enums.size() && !reported; m++)
                for (const std::string &v : enums[m]->values)
                {
                    const std::string prefix = lowerFirst(v);
                    for (const char *part : STATE_PARTS)
                        if (!reported && lowered(f.name) == lowered(prefix + part))
                        {
                            scan.errors.push_back(at(f.line) + "error: " + c.name + "::" + f.name + " looks meant as "
                                                  "the " + part + " method of the state " + enums[m]->name + "::" + v +
                                                  ", but it won't run: the name must be exactly " + prefix + part +
                                                  " (the state's name with a small first letter, then Enter, Process "
                                                  "or Exit)");
                            reportedEnums.insert(enums[m]->name);
                            reported = true;
                        }
                    const std::string rest = f.name.size() > prefix.size() ? f.name.substr(prefix.size()) : "";
                    if (!reported && f.name.rfind(prefix, 0) == 0 && !rest.empty() &&
                        std::isupper(static_cast<unsigned char>(rest[0])) && soundsLikeAStatePart(rest))
                    {
                        scan.warnings.push_back(at(f.line) + "warning: " + c.name + "::" + f.name +
                                                " looks like a method of the state " + enums[m]->name + "::" + v +
                                                ", but it won't run: a state's methods are " + prefix + "Enter, " +
                                                prefix + "Process and " + prefix + "Exit");
                        reportedEnums.insert(enums[m]->name);
                        reported = true;
                    }
                    if (reported)
                        break;
                }
            if (reported || f.overrides || enums.empty())
                continue;
            // Named like a state method of a state no enum has.
            for (const char *part : STATE_PARTS)
            {
                const std::string suffix = part;
                if (f.name.size() <= suffix.size() || f.name.compare(f.name.size() - suffix.size(), suffix.size(), suffix))
                    continue;
                const std::string state = upperFirst(f.name.substr(0, f.name.size() - suffix.size()));
                bool known = false;
                for (const ScriptEnum *e : enums)
                    for (const std::string &v : e->values)
                        known = known || upperFirst(v) == state;
                if (!known)
                    scan.warnings.push_back(at(f.line) + "warning: " + c.name + "::" + f.name + " is named like the " +
                                            part + " method of a state " + state + ", but " + enums[0]->name +
                                            " has no such state (its states: " + joined(enums[0]->values) +
                                            "), so it won't run as one");
            }
        }

        // A machine whose states have no code at all, unless a misnamed method explains it.
        for (const auto &[m, e] : withoutMethods)
            if (!reportedEnums.count(e->name))
            {
                const std::string first = lowerFirst(e->values[0]);
                scan.warnings.push_back(at(m->line) + "warning: " + c.name + "::" + m->member + " has no state "
                                        "methods, so its states do nothing. For the state " + e->values[0] +
                                        ", name them " + first + "Enter, " + first + "Process and " + first + "Exit");
            }
    }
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
        else if (s == "enum")
        {
            // enum [class|struct] NAME [: type] { A [= value], B, ... };
            size_t j = i + 1;
            if (j < t.size() && (t[j].text == "class" || t[j].text == "struct"))
                j++;
            const std::string name = j < t.size() && isIdentifier(t[j].text) ? t[j].text : "";
            size_t k = j + 1;
            while (k < t.size() && t[k].text != "{" && t[k].text != ";")
                k++;
            if (name.empty() || k >= t.size() || t[k].text != "{")
            {
                i = k; // a forward declaration, or an anonymous enum
                continue;
            }
            const size_t close = matching(t, k);
            if (scopes.empty()) // in a namespace or a class, DL_ENUM can't name it
            {
                ScriptEnum e{name, t[i].line, {}};
                bool expectName = true;
                for (size_t b = k + 1; b < close; b++)
                {
                    const std::string &v = t[b].text;
                    if (isOpen(v))
                        b = matching(t, b);
                    else if (v == ",")
                        expectName = true;
                    else if (expectName && isIdentifier(v))
                    {
                        e.values.push_back(v);
                        expectName = false;
                    }
                }
                scan.enums.push_back(e);
            }
            i = close + 1;
            continue;
        }
        else if (s == "class" || s == "struct")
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
                    scan.warnings.push_back(std::to_string(line) + ": warning: " + name +
                                            " is inside a namespace: register it with DL_TYPE yourself");
                else
                {
                    ScriptClass c{name, base, line, {}, {}, {}};
                    c.members = scanBody(t, k + 1, close, s == "struct", c, scan.errors);
                    scan.classes.push_back(std::move(c));
                }
            }
            i = close + 1;
            continue;
        }
        i++;
    }
    findStateMethods(scan);
    return scan;
}

std::set<std::string> handRegisteredTypes(const std::string &text)
{
    std::set<std::string> out;
    const std::string code = codeOnly(text);
    static const std::regex DL_TYPE_CALL(R"(\bDL_(?:TYPE|ENUM)\s*\(\s*([A-Za-z_]\w*))");
    for (std::sregex_iterator it(code.begin(), code.end(), DL_TYPE_CALL), end; it != end; ++it)
        out.insert((*it)[1].str());
    return out;
}

std::string scriptRegistration(const ScriptScan &scan, const std::string &includePath,
                               const std::set<std::string> &skip)
{
    std::string body;
    for (const ScriptEnum &e : scan.enums)
    {
        if (skip.count(e.name) || e.values.empty())
            continue;
        body += "DL_ENUM(" + e.name;
        for (const std::string &v : e.values)
            body += ",\n        DL_ENUM_VALUE(" + e.name + ", " + v + ")";
        body += ")\n";
    }
    for (const ScriptClass &c : scan.classes)
    {
        // The state tables (core/state_machine.h), in the struct DL_NODE befriends: state methods
        // may be private. Every machine over one enum shares its table.
        std::string tables, writes;
        std::set<std::string> written;
        for (const ScriptStateMachine &m : c.machines)
        {
            if (m.states.empty() || !written.insert(m.stateEnum).second)
                continue;
            const std::string E = m.stateEnum, entry = "StateEntry<" + c.name + ", " + E + ">",
                              table = "StateTable<" + c.name + ", " + E + ">";
            auto method = [&](const std::string &name) { return name.empty() ? "nullptr" : "&" + c.name + "::" + name; };
            tables += "    static constexpr " + entry + " " + E + "Entries[] = {\n";
            for (const ScriptStateMachine::State &st : m.states)
                tables += "        {" + E + "::" + st.value + ", " + method(st.enter) + ", " + method(st.process) +
                          ", " + method(st.exit) + "},\n";
            tables += "    };\n    static constexpr " + table + " " + E + "Table{" + E + "Entries, " +
                      std::to_string(m.states.size()) + "};\n";
            writes += "[[maybe_unused]] static const bool dl" + c.name + E + "TableWritten = (" + table +
                      "::written = &DlStateTables_" + c.name + "::" + E + "Table, true);\n";
        }
        if (!tables.empty())
            body += "// " + c.name + "'s state machines: each state's methods, found by their names.\n"
                    "struct DlStateTables_" + c.name + "\n{\n" + tables + "};\n" + writes;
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
           ": the registration of its scripts (their DL_TYPE) and enums.\n"
           "// Don't edit: it's written again when the header changes.\n\n"
           "#include \"" + includePath + "\"\n"
           "#include \"duality/nodes/object/node_ref.h\"\n\n" +
           body;
}
