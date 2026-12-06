// The command that builds a game, the same for Play, export and the type refresh: make in the
// game's folder with DUALITY set to the engine the editor belongs to. So a game folder can live
// anywhere; the DUALITY in its Makefile (`DUALITY ?= ../..`) is only the command line's default.
// On Windows it goes through the engine's tools/build.cmd, which starts MSYS2's make.

#pragma once

#include <string>
#include <vector>

enum class BuildHost : unsigned char
{
    Windows,
    Posix,
#ifdef _WIN32
    ThisOne = Windows,
#else
    ThisOne = Posix,
#endif
};

// `makeArguments` follow make: "pc", "DEBUG=1", "registry", "START_SCENE=..." (none for the ROM).
// `engineFolder` is UTF-8 with '/' separators.
std::vector<std::string> gameBuildCommand(const std::string &engineFolder,
                                          const std::vector<std::string> &makeArguments,
                                          BuildHost host = BuildHost::ThisOne);

// "C:/Users/x" -> "/c/Users/x": MSYS2's make would read the drive's ':' as a rule's colon.
std::string msysPath(const std::string &path);
