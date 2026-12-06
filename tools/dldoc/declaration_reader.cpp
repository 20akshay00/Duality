#include "tools/dldoc/declaration_reader.h"

#include <clang-c/Index.h>

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace fs = std::filesystem;

namespace {

std::string str(CXString s)
{
    const char *c = clang_getCString(s);
    std::string out = c ? c : "";
    clang_disposeString(s);
    return out;
}

// libclang needs Clang's own headers (stddef.h, the intrinsics): the resource folder
// lib/clang/VERSION beside the library, which it doesn't always find by itself when another
// program loads it (MSYS2's; Arch's since Clang 23 looks in /../lib/clang). The library is in
// bin/ on Windows and in lib/ elsewhere.
std::string resourceDir()
{
    fs::path lib;
#ifdef _WIN32
    HMODULE module = GetModuleHandleA("libclang.dll");
    char path[MAX_PATH];
    if (!module || !GetModuleFileNameA(module, path, MAX_PATH))
        return "";
    lib = fs::path(path).parent_path().parent_path() / "lib";
#else
    Dl_info info;
    if (!dladdr(reinterpret_cast<void *>(&clang_parseTranslationUnit), &info) || !info.dli_fname)
        return "";
    lib = fs::path(info.dli_fname).parent_path();
#endif
    std::error_code ec;
    for (const fs::directory_entry &e : fs::directory_iterator(lib / "clang", ec))
        if (e.is_directory(ec) && fs::exists(e.path() / "include" / "stddef.h", ec))
            return e.path().generic_string();
    return "";
}

// A path as a key: absolute, normalised, and on Windows in one case.
std::string pathKey(const std::string &path)
{
    std::error_code ec;
    std::string key = fs::weakly_canonical(fs::absolute(path, ec), ec).generic_string();
#ifdef _WIN32
    std::transform(key.begin(), key.end(), key.begin(), [](unsigned char c) { return char(std::tolower(c)); });
#endif
    return key;
}

std::string collapseSpaces(const std::string &s)
{
    std::string out;
    for (char c : s)
        if (std::isspace(static_cast<unsigned char>(c)))
        {
            if (!out.empty() && out.back() != ' ')
                out += ' ';
        }
        else
            out += c;
    while (!out.empty() && out.back() == ' ')
        out.pop_back();
    return out;
}

// The declaration as written, without a body (libclang's printer, terse).
std::string signature(CXCursor c)
{
    CXPrintingPolicy policy = clang_getCursorPrintingPolicy(c);
    clang_PrintingPolicy_setProperty(policy, CXPrintingPolicy_TerseOutput, 1);
    clang_PrintingPolicy_setProperty(policy, CXPrintingPolicy_PolishForDeclaration, 1);
    std::string s = collapseSpaces(str(clang_getCursorPrettyPrinted(c, policy)));
    clang_PrintingPolicy_dispose(policy);
    for (const char *end : {" {}", "{}", ";"})
        if (const size_t n = std::char_traits<char>::length(end); s.size() >= n && s.compare(s.size() - n, n, end) == 0)
            s.erase(s.size() - n);
    return s;
}

bool isClassKind(CXCursorKind k)
{
    return k == CXCursor_ClassDecl || k == CXCursor_StructDecl || k == CXCursor_ClassTemplate ||
           k == CXCursor_UnionDecl || k == CXCursor_ClassTemplatePartialSpecialization;
}

// Reachable from game code: public in each class it is in, and not in an anonymous namespace.
bool isPublic(CXCursor c)
{
    for (CXCursor at = c; !clang_Cursor_isNull(at) && clang_getCursorKind(at) != CXCursor_TranslationUnit;
         at = clang_getCursorSemanticParent(at))
    {
        const CX_CXXAccessSpecifier access = clang_getCXXAccessSpecifier(at);
        if (access == CX_CXXProtected || access == CX_CXXPrivate)
            return false;
        if (clang_getCursorKind(at) == CXCursor_Namespace && clang_Cursor_isAnonymous(at))
            return false;
    }
    return true;
}

std::string qualifiedName(CXCursor c)
{
    std::string name = str(clang_getCursorSpelling(c));
    for (CXCursor p = clang_getCursorSemanticParent(c);
         !clang_Cursor_isNull(p) && clang_getCursorKind(p) != CXCursor_TranslationUnit; p = clang_getCursorSemanticParent(p))
    {
        const std::string part = str(clang_getCursorSpelling(p));
        name = (part.empty() ? "(anonymous)" : part) + "::" + name;
    }
    return name;
}

struct Reader
{
    std::map<std::string, std::string> wanted; // path key -> the path as given
    std::map<CXFile, const std::string *> files; // a file seen -> its given path (nullptr: not wanted)
    std::vector<DeclarationDoc> *out = nullptr;
    // The last documented field: one declared beside it on its line shares its doc.
    const std::string *lastFieldFile = nullptr;
    int lastFieldLine = 0;
    std::string lastFieldScope, lastFieldText;

    const std::string *wantedFile(CXCursor c, int &line)
    {
        CXFile file = nullptr;
        unsigned l = 0;
        clang_getExpansionLocation(clang_getCursorLocation(c), &file, &l, nullptr, nullptr);
        line = int(l);
        if (!file)
            return nullptr;
        auto it = files.find(file);
        if (it == files.end())
        {
            const auto w = wanted.find(pathKey(str(clang_getFileName(file))));
            it = files.emplace(file, w == wanted.end() ? nullptr : &w->second).first;
        }
        return it->second;
    }
};

const char *kindName(CXCursorKind k)
{
    if (isClassKind(k))
        return "class";
    switch (k)
    {
    case CXCursor_EnumDecl:
        return "enum";
    case CXCursor_EnumConstantDecl:
        return "value";
    case CXCursor_CXXMethod:
    case CXCursor_FunctionDecl:
    case CXCursor_FunctionTemplate:
    case CXCursor_Constructor:
    case CXCursor_ConversionFunction:
        return "function";
    case CXCursor_FieldDecl:
    case CXCursor_VarDecl:
        return "variable";
    case CXCursor_TypeAliasDecl:
    case CXCursor_TypedefDecl:
    case CXCursor_TypeAliasTemplateDecl:
        return "alias";
    default:
        return nullptr;
    }
}

CXChildVisitResult visit(CXCursor c, CXCursor, CXClientData data)
{
    Reader &reader = *static_cast<Reader *>(data);
    const CXCursorKind k = clang_getCursorKind(c);
    // A friend function (fx12's `a + b`) is declared inside its class but belongs to the
    // namespace around it: it is read like a namespace's function.
    if (k == CXCursor_Namespace || k == CXCursor_LinkageSpec || k == CXCursor_FriendDecl)
        return CXChildVisit_Recurse;
    const char *kind = kindName(k);
    if (!kind)
        return CXChildVisit_Continue;
    int line = 0;
    const std::string *file = reader.wantedFile(c, line);
    if (!file)
        return CXChildVisit_Continue; // its members are in its file too
    const bool isType = isClassKind(k) || k == CXCursor_EnumDecl;
    if (isType && !clang_isCursorDefinition(c))
        return CXChildVisit_Continue; // a forward declaration

    std::string comment = str(clang_Cursor_getRawCommentText(c));
    if (comment.find("@page") != std::string::npos)
        comment.clear(); // the file's page block, not this declaration's doc
    std::string text = comment.empty() ? "" : docText(comment);

    const CXCursor parent = clang_getCursorSemanticParent(c);
    const CXCursorKind parentKind = clang_getCursorKind(parent);
    const std::string scope =
        isClassKind(parentKind) || parentKind == CXCursor_EnumDecl ? str(clang_getCursorSpelling(parent)) : "";

    // Fields declared together (`int left = 0, right = 0;`) share the first one's doc.
    if (k == CXCursor_FieldDecl || k == CXCursor_VarDecl)
    {
        if (text.empty() && file == reader.lastFieldFile && line == reader.lastFieldLine && scope == reader.lastFieldScope)
            text = reader.lastFieldText;
        else if (!text.empty())
        {
            reader.lastFieldFile = file;
            reader.lastFieldLine = line;
            reader.lastFieldScope = scope;
            reader.lastFieldText = text;
        }
    }

    if (isType || !text.empty() || k == CXCursor_EnumConstantDecl) // every value: an enum entry lists them
    {
        DeclarationDoc d;
        d.kind = kind;
        d.scope = scope;
        d.name = str(clang_getCursorSpelling(c));
        d.qualified = qualifiedName(c);
        d.signature = k == CXCursor_EnumConstantDecl ? d.name : signature(c);
        d.text = text;
        d.file = *file;
        d.line = line;
        d.isPublic = isPublic(c);
        d.isVirtual = k == CXCursor_CXXMethod && clang_CXXMethod_isVirtual(c);
        d.isStatic = (k == CXCursor_CXXMethod && clang_CXXMethod_isStatic(c)) ||
                     (k == CXCursor_VarDecl && isClassKind(parentKind));
        reader.out->push_back(std::move(d));
    }
    return isType ? CXChildVisit_Recurse : CXChildVisit_Continue;
}

bool hasDocLine(const std::string &path)
{
    std::ifstream in(path, std::ios::binary);
    std::string line;
    while (std::getline(in, line))
    {
        const size_t first = line.find_first_not_of(" \t");
        if (first != std::string::npos && line.compare(first, 3, "///") == 0)
            return true;
    }
    return false;
}

// Parses one translation unit (a file, or `unsaved` text under that name) and reads the
// declarations of `wanted` files.
void readUnit(CXIndex index, const std::string &name, const std::string *unsaved, const std::vector<std::string> &wanted,
              const std::vector<std::string> &args, std::vector<DeclarationDoc> &out, std::vector<std::string> &errors)
{
    std::vector<const char *> argv;
    for (const std::string &a : args)
        argv.push_back(a.c_str());
    CXUnsavedFile file{name.c_str(), unsaved ? unsaved->c_str() : "", static_cast<unsigned long>(unsaved ? unsaved->size() : 0)};
    CXTranslationUnit tu = clang_parseTranslationUnit(
        index, name.c_str(), argv.data(), int(argv.size()), unsaved ? &file : nullptr, unsaved ? 1 : 0,
        CXTranslationUnit_SkipFunctionBodies | CXTranslationUnit_KeepGoing);
    if (!tu)
    {
        errors.push_back(name + ": libclang couldn't parse it");
        return;
    }
    int reported = 0;
    for (unsigned i = 0; i < clang_getNumDiagnostics(tu); i++)
    {
        CXDiagnostic d = clang_getDiagnostic(tu, i);
        if (clang_getDiagnosticSeverity(d) >= CXDiagnostic_Error && reported++ < 5)
            errors.push_back(str(clang_formatDiagnostic(d, CXDiagnostic_DisplaySourceLocation)));
        clang_disposeDiagnostic(d);
    }
    Reader reader;
    for (const std::string &w : wanted)
        reader.wanted.emplace(pathKey(w), w);
    reader.out = &out;
    clang_visitChildren(clang_getTranslationUnitCursor(tu), visit, &reader);
    clang_disposeTranslationUnit(tu);
}

} // namespace

std::vector<DeclarationDoc> readDeclarations(const std::vector<std::string> &files,
                                             const std::vector<std::string> &includeDirs,
                                             std::vector<std::string> &errors)
{
    std::vector<std::string> args = {"-x", "c++", "-std=c++20", "-Wno-everything"};
    for (const std::string &dir : includeDirs)
        args.push_back("-I" + dir);
    if (const std::string resources = resourceDir(); !resources.empty())
        args.push_back("-resource-dir=" + resources);

    std::vector<std::string> headers, sources;
    for (const std::string &f : files)
        (fs::path(f).extension() == ".h" ? headers : sources).push_back(f);

    std::vector<DeclarationDoc> out;
    CXIndex index = clang_createIndex(0, 0);
    if (!headers.empty())
    {
        // One unit for all the headers: a file that includes each by its absolute path.
        std::string all;
        for (const std::string &h : headers)
        {
            std::error_code ec;
            all += "#include \"" + fs::absolute(h, ec).generic_string() + "\"\n";
        }
        readUnit(index, "dldoc_headers.cpp", &all, headers, args, out, errors);
    }
    for (const std::string &s : sources)
        if (hasDocLine(s))
            readUnit(index, s, nullptr, {s}, args, out, errors);
    clang_disposeIndex(index);
    return out;
}
