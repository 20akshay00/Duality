// The emulators Play can run a DS build in: a list the user names and fills in (Edit > Editor
// settings, Paths), kept in the per-user settings. Each has a program and its arguments, in which
// {rom} stands for the ROM's path, so an emulator that wants flags before the ROM can have them.

#pragma once

#include <string>
#include <vector>

struct EmulatorEntry
{
    std::string name;      // shown as a Play target; unique in the list, not empty
    std::string path;      // the program
    std::string arguments; // "" for DEFAULT_EMULATOR_ARGUMENTS
};

inline constexpr const char *DEFAULT_EMULATOR_ARGUMENTS = "{rom}";

// The command line: the program, then the arguments split at spaces (double quotes keep spaces
// together and are dropped), with each {rom} replaced by `rom`. A word that becomes empty is kept.
std::vector<std::string> emulatorCommand(const EmulatorEntry &emulator, const std::string &rom);

// The emulator named `name`, or the first if none has that name (it was removed or renamed);
// nullptr for an empty list.
const EmulatorEntry *findEmulator(const std::vector<EmulatorEntry> &emulators, const std::string &name);

// Why the emulator at `index` can't be called `name`: empty, or another one's name. "" if it can.
std::string emulatorNameProblem(const std::vector<EmulatorEntry> &emulators, size_t index, const std::string &name);
