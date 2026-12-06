// Whole files as strings, for the converters and the programs that run them.

#pragma once

#include <string>

// The file's bytes into `out`; false if it can't be opened.
bool readTextFile(const std::string &path, std::string &out);

// Writes `contents` unless the file already holds exactly that: an unchanged generated .cpp keeps its
// time stamp, so make doesn't rebuild the ROM.
void writeTextIfChanged(const std::string &path, const std::string &contents);
