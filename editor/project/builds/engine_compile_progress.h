// EngineCompileProgress: how far a build is with compiling the engine, read from what the build
// writes as it goes. The first build with a set of compiler flags (a new install, changed engine
// limits) compiles all of the engine, which takes minutes, so the editor counts it off.
//
// duality.mk writes one line before such a build ("  ENGINE  278 engine files to compile") and one per
// file compiled ("  HOSTCXX [duality] core/hash.cpp"; the game's own files have no [...]).

#pragma once

#include <string>
#include <string_view>

class EngineCompileProgress
{
public:
    // The next piece of the build's output, cut anywhere.
    void read(std::string_view output);

    // Engine files the build said it would compile; 0 when it announced none (fewer than 20, or a
    // changed header, which make finds out as it goes).
    int total() const { return total_; }
    // Engine files compiled so far, never past total() when there is one.
    int compiled() const;
    // "120/278", or "" when no compile was announced.
    std::string text() const;

private:
    void readLine(std::string_view line);

    std::string partial_; // the line the last piece ended in
    int total_ = 0, compiled_ = 0;
};
