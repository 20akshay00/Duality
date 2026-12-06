// What the Output panel colours in a log line: plain C++, no ImGui, so it's tested
// (tests/editor/output_log/test_log_highlight.cpp).
//
//   "Play: building"                         -> "Play:" a prefix
//   "  CXX     build/gen/source/cave.h.cpp"  -> "CXX" a build step, the path a location
//   "source/cave.h:42:5: error: 'x' ..."     -> the location, then 'x' a name
//
// A location is a path with a '/' or '\' or an extension, optionally followed by :line[:column].

#pragma once

#include <string>
#include <vector>

enum class LogPart : unsigned char
{
    Plain,
    Prefix,    // a leading "Word:" (who says it: Play, Export ...)
    BuildStep, // a build tool's step word at the start (CXX, LD, NDSTOOL ...)
    Location,  // a file, maybe with :line[:column]
    Name,      // 'quoted' or "quoted"
};

struct LogSpan
{
    size_t begin, end; // bytes of the line, begin <= x < end
    LogPart part;
};

// The line cut into spans that cover it, in order (none for an empty line).
std::vector<LogSpan> highlightLogLine(const std::string &line);
