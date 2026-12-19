// A filter's match: `part` anywhere in `text`, ignoring case (ASCII). The Strings panel's filter and
// the inspector's key suggestions.
#pragma once

#include <algorithm>
#include <cctype>
#include <string>

inline bool containsNoCase(const std::string &text, const std::string &part)
{
    return std::search(text.begin(), text.end(), part.begin(), part.end(), [](char a, char b) {
               return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b));
           }) != text.end();
}
