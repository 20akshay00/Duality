// dlscript: a script header -> the file that registers its scripts (their DL_TYPE) and the
// value names of its file-scope enums (DL_ENUM), and the table of each StateMachine member, built
// from the methods named after the states. Errors (a state method misnamed or of the wrong shape)
// stop the build with the method it expected.
//
//   dlscript source/player.h build/gen/source/player.h.cpp [OTHER_SOURCES...]
//
// A script is a game class written in one header with DL_NODE in its body; its public
// fields, signals, getter / setter pairs and void methods are what the editor sets and
// connects (duality/asset_pipeline/source_code/script_scanner.h). The output includes the header and lists
// them; duality.mk compiles it as one of the game's sources. A class that already has a
// DL_TYPE (in the header or one of OTHER_SOURCES, the game's .cpp files) is left to it, and so
// is an enum with a DL_ENUM.
//
// A PC program built once for all games (duality/build/tools/), from the engine's tools
// only: it runs before any game code is compiled. The output is written only when it
// changes, so an edit that changes no member list recompiles nothing more.

#include "duality/asset_pipeline/source_code/script_scanner.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace {

bool readText(const std::string &path, std::string &text)
{
    std::ifstream in(path, std::ios::binary);
    std::stringstream s;
    s << in.rdbuf();
    text = s.str();
    return bool(in);
}

} // namespace

int main(int argc, char **argv)
{
    if (argc < 3)
    {
        std::fprintf(stderr, "usage: dlscript HEADER OUTPUT.cpp [OTHER_SOURCES...]\n");
        return 2;
    }
    namespace fs = std::filesystem;
    const std::string header = argv[1], output = argv[2];
    std::string text;
    if (!readText(header, text))
    {
        std::fprintf(stderr, "%s: error: can't read it\n", header.c_str());
        return 1;
    }
    const ScriptScan scan = scanScripts(text);
    for (const std::string &w : scan.warnings)
        std::fprintf(stderr, "%s:%s\n", header.c_str(), w.c_str()); // "LINE: warning: text"
    for (const std::string &e : scan.errors)
        std::fprintf(stderr, "%s:%s\n", header.c_str(), e.c_str()); // "LINE: error: text"
    if (!scan.errors.empty())
        return 1; // the old output stays, but make stops here

    std::set<std::string> registered = handRegisteredTypes(text);
    for (int i = 3; i < argc; i++)
    {
        std::string other;
        if (readText(argv[i], other))
            registered.merge(handRegisteredTypes(other));
    }

    // The header as the output's #include names it: relative to the output's folder.
    std::error_code ec;
    const fs::path outFolder = fs::absolute(output, ec).parent_path();
    const std::string include = fs::absolute(header, ec).lexically_relative(outFolder).generic_string();
    std::string generated = scriptRegistration(scan, include, registered);
    if (generated.empty())
        generated = "// Written by dlscript: " + header + " has no scripts to register.\n";

    std::string old;
    if (readText(output, old) && old == generated)
        return 0;
    fs::create_directories(outFolder, ec);
    std::ofstream out(output, std::ios::binary);
    out << generated;
    if (!out)
    {
        std::fprintf(stderr, "%s: error: can't write it\n", output.c_str());
        return 1;
    }
    return 0;
}
