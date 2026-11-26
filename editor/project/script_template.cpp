#include "editor/project/script_template.h"

#include "editor/project/type_catalog.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <set>

namespace {

bool isUpper(char c) { return std::isupper(static_cast<unsigned char>(c)) != 0; }
bool isLower(char c) { return std::islower(static_cast<unsigned char>(c)) != 0; }
bool isDigit(char c) { return std::isdigit(static_cast<unsigned char>(c)) != 0; }
bool isAlnum(char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0; }

int lineOf(const std::string &text, const std::string &what)
{
    const size_t at = text.find(what);
    return at == std::string::npos ? 0 : 1 + int(std::count(text.begin(), text.begin() + long(at), '\n'));
}

} // namespace

std::string scriptClassName(const std::string &nodeName)
{
    std::string out;
    bool startWord = true;
    for (char c : nodeName)
    {
        if (!isAlnum(c))
        {
            startWord = true;
            continue;
        }
        if (out.empty() && isDigit(c))
            continue; // a class name can't start with a digit
        out += startWord ? char(std::toupper(static_cast<unsigned char>(c))) : c;
        startWord = false;
    }
    return out;
}

std::string scriptFileStem(const std::string &className)
{
    std::string out;
    for (size_t i = 0; i < className.size(); i++)
    {
        const char c = className[i];
        if (isUpper(c) && i > 0)
        {
            const char prev = className[i - 1];
            const bool nextLower = i + 1 < className.size() && isLower(className[i + 1]);
            if (isLower(prev) || (isUpper(prev) && nextLower)) // "PlayerShip", "HUDLabel"; not "Sprite2D"
                out += '_';
        }
        out += char(std::tolower(static_cast<unsigned char>(c)));
    }
    return out;
}

std::string scriptClassProblem(const std::string &name, const TypeCatalog &catalog)
{
    if (name.empty())
        return "a class needs a name";
    if (isDigit(name[0]))
        return "a class name can't start with a digit";
    for (char c : name)
        if (!isAlnum(c) && c != '_')
            return "letters, digits and _ only";
    static const std::set<std::string> KEYWORDS = {
        "alignas", "alignof", "auto", "bool", "break", "case", "catch", "char", "class", "const", "constexpr",
        "continue", "default", "delete", "do", "double", "else", "enum", "explicit", "extern", "false", "float",
        "for", "friend", "goto", "if", "inline", "int", "long", "namespace", "new", "noexcept", "nullptr",
        "operator", "private", "protected", "public", "return", "short", "signed", "sizeof", "static", "struct",
        "switch", "template", "this", "throw", "true", "try", "typedef", "typename", "union", "unsigned", "using",
        "virtual", "void", "volatile", "while"};
    if (KEYWORDS.count(name))
        return "'" + name + "' is a C++ keyword";
    if (const CatalogType *t = catalog.find(name))
        return "there is a type called " + name + (t->game ? " in the game" : " in the engine");
    return "";
}

std::string scriptFolderProblem(const std::string &folder)
{
    const std::filesystem::path p(folder);
    if (folder.empty() || p.is_absolute() || p.has_root_name())
        return "a folder in the project, such as source";
    std::string first;
    for (const auto &part : p.lexically_normal())
    {
        if (part == "..")
            return "a folder in the project, such as source";
        if (first.empty())
            first = part.generic_string();
    }
    if (first != "source")
        return "source, or a folder in it: the build compiles source/";
    return "";
}

std::string scriptBaseInclude(const CatalogType &base, const std::string &folder, std::string &problem)
{
    std::string file = base.file;
    std::replace(file.begin(), file.end(), '\\', '/');
    if (file.empty())
    {
        problem = "where " + base.name + " is declared isn't known (build the game once)";
        return "";
    }
    if (!base.game)
    {
        // The engine's: from its folder named duality ("duality/nodes/2d/sprite2d.h").
        file = "/" + file; // a path that starts at that folder: "duality/nodes/..."
        const size_t at = file.rfind("/duality/");
        if (at == std::string::npos)
        {
            problem = base.name + " is declared in " + file + ", outside the engine's folder";
            return "";
        }
        return file.substr(at + 1);
    }
    const std::string ext = std::filesystem::path(file).extension().string();
    if (ext != ".h" && ext != ".hpp")
    {
        problem = base.name + " is declared in " + file + ": a class to derive from must be in a header";
        return "";
    }
    return std::filesystem::path(file).lexically_relative(std::filesystem::path(folder)).generic_string();
}

ScriptFiles scriptFiles(const std::string &className, const std::string &baseName, const std::string &include,
                        const std::string &folder)
{
    const std::string stem = scriptFileStem(className);
    std::string dir = std::filesystem::path(folder).lexically_normal().generic_string();
    while (!dir.empty() && dir.back() == '/')
        dir.pop_back();
    ScriptFiles out;
    out.headerPath = dir + "/" + stem + ".h";
    out.sourcePath = dir + "/" + stem + ".cpp";

    out.header = "// " + className + ": a node type of the game (a script), derived from " + baseName +
                 ".\n"
                 "\n"
                 "#pragma once\n"
                 "\n"
                 "#include \"" + include + "\"\n"
                 "\n"
                 "/// TODO: what a " + className + " is, in one sentence (the editor's tooltips show it).\n"
                 "class " + className + " : public " + baseName + "\n"
                 "{\n"
                 "    DL_NODE(" + className + ", " + baseName + ")\n"
                 "\n"
                 "public:\n"
                 "    // A property the editor shows and scenes set: a field with a /// doc, listed in\n"
                 "    // DL_TYPE (" + stem + ".cpp) as DL_FIELD(speed).\n"
                 "    //     /// How fast it moves, in pixels per frame.\n"
                 "    //     fx12 speed = 2;\n"
                 "\n"
                 "    void ready() override;   // once, the first time it enters the tree\n"
                 "    void process() override; // every frame\n"
                 "};\n";

    out.source = "#include \"" + stem + ".h\"\n"
                 "\n"
                 "void " + className + "::ready()\n"
                 "{\n"
                 "}\n"
                 "\n"
                 "void " + className + "::process()\n"
                 "{\n"
                 "}\n"
                 "\n"
                 "// The type's registration: its name in scene files, and what the editor can set and\n"
                 "// connect (DL_FIELD(speed), DL_SIGNAL(hit), DL_METHOD(open)).\n"
                 "DL_TYPE(" + className + ");\n";

    out.classLine = lineOf(out.header, "\nclass ") + 1;
    out.readyLine = lineOf(out.source, "::ready()");
    return out;
}
