// dldoc: the reference docs of the engine and a game -> build/docs.json, for the editor
// (tooltips, the add-node dialog, the Docs panel). docs/learning/phase-log.md, step 3j.
//
//   dldoc --out build/docs.json --engine-root DUALITY/duality [--doc-root source ...]
//
// A PC program built once for all games (duality/build/tools/), like dlproject: it reads
// source files, it doesn't link them, so it needs no game code. It uses libclang
// (tools/dldoc/declaration_reader.h) and so loads LLVM's DLLs, which is why it is apart
// from dlscene: a ROM build doesn't need it. The registrations (DL_TYPE lists), pages and
// the JSON are duality/asset_pipeline/source_code/doc_extractor.h's.
//
// The engine's headers are read but those of platform/nds (libnds), platform/pc and the
// tools: they hold no game-facing API. A game type or member without a doc is one warning
// line; the engine's are a failing test (tests/dldoc).

#include "duality/asset_pipeline/source_code/doc_extractor.h"
#include "tools/dldoc/declaration_reader.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace {

int usage()
{
    std::fprintf(stderr, "usage: dldoc --out FILE.json --engine-root DIR [--doc-root DIR ...]\n");
    return 2;
}

bool engineApi(const std::string &path)
{
    for (const char *skip : {"/platform/nds/", "/platform/pc/", "/pc_tools/", "/tools/"})
        if (path.find(skip) != std::string::npos)
            return false;
    return true;
}

void writeIfChanged(const std::string &path, const std::string &text)
{
    std::ifstream in(path, std::ios::binary);
    std::stringstream old;
    old << in.rdbuf();
    if (in && old.str() == text)
        return;
    std::ofstream(path, std::ios::binary) << text;
}

} // namespace

int main(int argc, char **argv)
{
    std::string out, engineRoot;
    std::vector<std::string> gameRoots;
    for (int i = 1; i < argc; i++)
    {
        const std::string arg = argv[i];
        if ((arg == "--out" || arg == "--engine-root") && i + 1 < argc)
            (arg == "--out" ? out : engineRoot) = argv[++i];
        else if (arg == "--doc-root" && i + 1 < argc)
            gameRoots.push_back(argv[++i]);
        else
            return usage();
    }
    if (out.empty() || engineRoot.empty())
        return usage();

    std::vector<std::string> files, parsed;
    for (const std::string &f : findSourceFiles(engineRoot))
    {
        files.push_back(f);
        if (engineApi("/" + f.substr(engineRoot.size()))) // the part under the root
            parsed.push_back(f);
    }
    for (const std::string &root : gameRoots)
        for (const std::string &f : findSourceFiles(root))
        {
            files.push_back(f);
            parsed.push_back(f);
        }

    // -I: the engine's root's parent ("duality/..." includes) and the game's folder.
    const std::string repo = std::filesystem::path(engineRoot).parent_path().generic_string();
    std::vector<std::string> errors;
    const std::vector<DeclarationDoc> declarations = readDeclarations(parsed, {repo.empty() ? "." : repo, ".", "build/tables"}, errors); // build/tables: the game's tables.h
    const DocSet docs = extractDocs(files, declarations, errors);
    for (const std::string &e : errors)
        std::fprintf(stderr, "dldoc: warning: %s\n", e.c_str());

    // One line for all of them, naming the first few: a game in progress has many.
    std::vector<std::string> missing;
    for (const std::string &root : gameRoots)
        for (const std::string &name : undocumented(docs, root))
            missing.push_back(name);
    if (!missing.empty())
    {
        std::string list;
        for (size_t i = 0; i < missing.size() && i < 4; i++)
            list += (i ? ", " : "") + missing[i];
        std::fprintf(stderr, "dldoc: warning: %d game types and members have no /// doc (%s%s); the editor's "
                             "tooltips show them\n",
                     int(missing.size()), list.c_str(), missing.size() > 4 ? ", ..." : "");
    }
    writeIfChanged(out, docsJson(docs));
    return 0;
}
