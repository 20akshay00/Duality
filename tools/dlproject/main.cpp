// dlproject: a game's project.json -> build/project.mk, which duality.mk includes.
//
//   dlproject project.json build/project.mk
//
// A PC program built once for all games (duality/build/tools/), from the engine's
// tools only: no game code, so it can run before anything else is built. The
// settings it reads and checks are in duality/asset_pipeline/project/project_file.h.

#include "duality/asset_pipeline/project/project_file.h"

#include <cstdio>
#include <fstream>
#include <sstream>

int main(int argc, char **argv)
{
    if (argc != 3)
    {
        std::fprintf(stderr, "usage: dlproject project.json build/project.mk\n");
        return 2;
    }
    std::ifstream in(argv[1], std::ios::binary);
    std::stringstream text;
    text << in.rdbuf();
    if (!in)
    {
        std::fprintf(stderr, "%s: error: can't read it\n", argv[1]);
        return 1;
    }
    ProjectFile project;
    std::vector<std::string> errors;
    if (!readProjectFile(text.str(), project, errors))
    {
        for (const std::string &e : errors)
            std::fprintf(stderr, "%s: error: %s\n", argv[1], e.c_str());
        return 1;
    }
    std::ofstream out(argv[2], std::ios::binary);
    out << projectMakefile(project);
    if (!out)
    {
        std::fprintf(stderr, "dlproject: error: can't write %s\n", argv[2]);
        return 1;
    }
    return 0;
}
