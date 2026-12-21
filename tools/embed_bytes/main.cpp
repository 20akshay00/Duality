// embed_bytes: writes files' bytes as C++ arrays in one .cpp (byte_array.h), so a program can carry
// them without #embed. editor.mk and duality.mk (the PC host) run it for the IBM Plex fonts of
// duality/pc_tools/monitor/monitor_style.cpp.
//
//     embed_bytes OUT.cpp NAME FILE [NAME FILE ...]

#include "tools/embed_bytes/byte_array.h"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

int main(int argc, char **argv)
{
    if (argc < 4 || argc % 2 != 0)
    {
        std::fprintf(stderr, "usage: embed_bytes OUT.cpp NAME FILE [NAME FILE ...]\n");
        return 2;
    }

    // One array per NAME FILE pair
    std::string cpp = "// Written by tools/embed_bytes: do not edit.\n\n";
    for (int i = 2; i < argc; i += 2)
    {
        std::ifstream in(argv[i + 1], std::ios::binary);
        if (!in)
        {
            std::fprintf(stderr, "embed_bytes: cannot read %s\n", argv[i + 1]);
            return 1;
        }
        const std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        cpp += byteArrayCpp(argv[i], bytes);
    }

    // The output, written whole
    std::ofstream out(argv[1], std::ios::binary);
    out << cpp;
    if (!out)
    {
        std::fprintf(stderr, "embed_bytes: cannot write %s\n", argv[1]);
        return 1;
    }
    return 0;
}
