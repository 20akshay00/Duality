#include "editor/project/node_types/property_label.h"

#include <cctype>

std::string propertyLabel(const std::string &name)
{
    auto upper = [](char c) { return std::isupper(static_cast<unsigned char>(c)) != 0; };
    auto lower = [](char c) { return std::islower(static_cast<unsigned char>(c)) != 0; };
    std::string out;
    for (size_t i = 0; i < name.size(); i++)
    {
        const char c = name[i];
        if (c == '_')
        {
            if (!out.empty() && out.back() != ' ')
                out += ' ';
            continue;
        }
        // A word starts at a capital after a small letter ("runSpeed"), or at the last
        // capital of a run before a small letter ("HUDLabel" -> "HUD Label").
        if (i > 0 && upper(c) && (lower(name[i - 1]) || (upper(name[i - 1]) && i + 1 < name.size() && lower(name[i + 1]))))
            if (!out.empty() && out.back() != ' ')
                out += ' ';
        const bool startsWord = out.empty() || out.back() == ' ';
        out += startsWord ? char(std::toupper(static_cast<unsigned char>(c))) : c;
    }
    return out;
}
