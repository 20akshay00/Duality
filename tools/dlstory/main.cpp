// dlstory: one ink story, compiled by inklecate to JSON, -> the binary inkcpp's runtime plays.
//
//   dlstory build/dialogue/intro.ink.json build/nitrofs/dialogue/intro.bin
//
// A PC program built once for all games (duality/build/tools/), from inkcpp's compiler only
// (third_party/inkcpp). duality.mk runs it after inklecate for each story in DIALOGUEDIR. The
// binary is the same for the DS and the PC host: both are little-endian.
//
// Before compiling, it bakes RichTextLabel markup ([color=gold], [wait=0.5], ...) in the story's
// text into the codes the DS reads (duality/asset_pipeline/fonts/markup_baker.h). In ink's JSON a
// line's text is a string starting with '^'; a tag's text sits between "#" and "/#" and is left as
// it is. ink reads '[' and ']' in a choice line itself: markup there needs them escaped (\[, \]).
// Every text, tags too, is turned into Latin-1, the fonts' one byte per character
// (duality/asset_pipeline/fonts/latin1_text.h); the JSON goes to the compiler as an object, so
// nothing writes those bytes out as JSON text (which must be UTF-8).

#define INK_EXPOSE_JSON // compiler.h's run() for a JSON object (compiler.cpp always defines it)
#include "compiler.h"
#include "json.hpp" // inkcpp's copy of nlohmann::json
#include "duality/asset_pipeline/fonts/latin1_text.h"
#include "duality/asset_pipeline/fonts/markup_baker.h"

#include <cstdio>
#include <exception>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {

// Bakes every text string in `node` and makes it Latin-1; false (after printing why) at the first bad
// tag or character.
bool bakeStory(nlohmann::json &node, const char *path)
{
    if (node.is_object())
    {
        for (auto &[key, child] : node.items())
            if (key != "#" && !bakeStory(child, path)) // "#": an old-style tag
                return false;
        return true;
    }
    if (!node.is_array())
        return true;
    bool inTag = false;
    for (nlohmann::json &child : node)
    {
        if (child.is_string())
        {
            const std::string &text = child.get_ref<const std::string &>();
            if (text == "#" || text == "/#")
                inTag = text == "#";
            else if (text.size() > 1 && text[0] == '^')
            {
                // Latin-1 first, then the markup: its codes' arguments may be any byte (not UTF-8).
                std::string latin1, error;
                if (!latin1FromUtf8(text.substr(1), latin1, error))
                {
                    std::fprintf(stderr, "%s: error: in \"%s\": %s\n", path, text.c_str() + 1, error.c_str());
                    return false;
                }
                std::string baked = latin1;
                if (!inTag && !bakeMarkup(latin1, baked, error))
                {
                    std::fprintf(stderr, "%s: error: markup in \"%s\": %s\n", path, text.c_str() + 1, error.c_str());
                    return false;
                }
                child = "^" + baked;
            }
        }
        else if (!bakeStory(child, path))
            return false;
    }
    return true;
}

} // namespace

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
        std::ifstream in(argv[1], std::ios::binary);
        if (!in)
            throw std::runtime_error("can't read the file");
        nlohmann::json story = nlohmann::json::parse(in);
        if (!bakeStory(story, argv[1]))
        {
            std::remove(argv[2]);
            return 1;
        }
        ink::compiler::run(story, argv[2], &results); // the object itself: its text is Latin-1 now, not UTF-8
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
