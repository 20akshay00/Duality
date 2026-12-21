#include "duality/platform/three_d/texel_format.h"

#include <cstring>

namespace
{
constexpr const char *NAMES[] = {"", "A3I5", "Palette4", "Palette16", "Palette256", "Compressed4x4", "A5I3", "Direct"};
}

const char *texelFormatName(TexelFormat f)
{
    const int i = int(f);
    return i >= 1 && i <= 7 ? NAMES[i] : "?";
}

bool texelFormatFromName(const char *name, TexelFormat &out)
{
    for (int i = 1; i <= 7; i++)
        if (std::strcmp(name, NAMES[i]) == 0)
        {
            out = TexelFormat(i);
            return true;
        }
    return false;
}
