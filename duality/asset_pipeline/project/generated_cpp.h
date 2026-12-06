// What a folder's conversion gives dlscene: one generated .cpp (art.cpp, scenes.cpp, ...), or the
// problems that stop the build. The converters only fill this in; dlscene prints and writes it, so
// the tests can run a whole folder's conversion and read its messages.

#pragma once

#include <string>
#include <vector>

struct GeneratedCpp
{
    std::string cpp;
    std::vector<std::string> errors;   // whole lines ("file: error: message"); any one fails the build
    std::vector<std::string> warnings; // whole lines, printed before the errors
    std::vector<std::string> report;   // printed only when `cpp` differs from the file it replaces
    bool ok() const { return errors.empty(); }
};
