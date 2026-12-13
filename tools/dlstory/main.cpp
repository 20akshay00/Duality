// dlstory: one ink story, compiled by inklecate to JSON, -> the binary inkcpp's runtime plays.
//
//   dlstory build/dialogue/intro.ink.json build/nitrofs/dialogue/intro.bin
//
// A PC program built once for all games (duality/build/tools/), from inkcpp's compiler only
// (third_party/inkcpp). duality.mk runs it after inklecate for each story in DIALOGUEDIR. The
// binary is the same for the DS and the PC host: both are little-endian.

#include "compiler.h"

#include <cstdio>
#include <exception>

int main(int argc, char **argv)
{
    if (argc != 3)
    {
        std::fprintf(stderr, "usage: dlstory STORY.ink.json STORY.bin\n");
        return 2;
    }
    ink::compiler::compilation_results results;
    try
    {
        ink::compiler::run(argv[1], argv[2], &results);
    }
    catch (const std::exception &error) // inkcpp reports a file it can't read or parse by throwing
    {
        std::fprintf(stderr, "%s: error: %s\n", argv[1], error.what());
        std::remove(argv[2]);
        return 1;
    }
    for (const std::string &warning : results.warnings)
        std::fprintf(stderr, "%s: warning: %s\n", argv[1], warning.c_str());
    for (const std::string &error : results.errors)
        std::fprintf(stderr, "%s: error: %s\n", argv[1], error.c_str());
    if (!results.errors.empty())
    {
        std::remove(argv[2]);
        return 1;
    }
    return 0;
}
