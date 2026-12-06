// What the Output panel colours in a log line (editor/output_log/log_highlight.h).

#include "editor/output_log/log_highlight.h"
#include "tests/check.h"

#include <string>

namespace {

// The line with each coloured span bracketed by its kind's letter: P prefix, B build step,
// L location, N name.
std::string marked(const std::string &line)
{
    std::string out;
    for (const LogSpan &s : highlightLogLine(line))
    {
        const std::string text = line.substr(s.begin, s.end - s.begin);
        switch (s.part)
        {
        case LogPart::Plain: out += text; break;
        case LogPart::Prefix: out += "P[" + text + "]"; break;
        case LogPart::BuildStep: out += "B[" + text + "]"; break;
        case LogPart::Location: out += "L[" + text + "]"; break;
        case LogPart::Name: out += "N[" + text + "]"; break;
        }
    }
    return out;
}

} // namespace

TEST(log_highlight_build_steps_prefixes_locations_and_names)
{
    CHECK(marked("  CXX     build/gen/source/cave.h.cpp") == "  B[CXX]     L[build/gen/source/cave.h.cpp]");
    CHECK(marked("  NDSTOOL showcase.nds") == "  B[NDSTOOL] L[showcase.nds]");
    CHECK(marked("Play: waiting for the game's types to update") == "P[Play:] waiting for the game's types to update");
    CHECK(marked("source/cave.h:42:5: error: 'lantern' was not declared") ==
          "L[source/cave.h:42:5]: error: N['lantern'] was not declared");
    CHECK(marked("Opened Hinge (C:\\games\\hinge)") == "Opened Hinge (L[C:\\games\\hinge])");
    CHECK(marked("Saved \"scenes/menu.scene.json\".") == "Saved N[\"scenes/menu.scene.json\"].");
}

TEST(log_highlight_leaves_ordinary_words_alone)
{
    CHECK(marked("Nothing to see, e.g. 0.5 of it.") == "Nothing to see, e.g. 0.5 of it.");
    CHECK(marked("Error: x") == "P[Error:] x");
    CHECK(marked("an UPPER word") == "an UPPER word"); // not indented: not a build step
    CHECK(marked("it's the player's") == "it's the player's");
    CHECK(highlightLogLine("").empty());
}
