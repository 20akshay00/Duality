// byteArrayCpp: a file's bytes as a C++ definition, for embed_bytes (main.cpp beside it). It does
// what #embed does, for compilers that lack it: the release editor is built with an older compiler,
// so that it runs on older Linux systems (docs/architecture.md, "Portable Linux builds").

#pragma once

#include <cstdio>
#include <string>
#include <vector>

// `extern const unsigned char NAME[] = {...};` and `extern const unsigned NAME_size = N;`. Both are
// extern: a const at namespace scope is otherwise private to its file. The array ends with one extra
// 0, which NAME_size leaves out, so an empty file still gives a valid array.
inline std::string byteArrayCpp(const std::string &name, const std::vector<unsigned char> &bytes)
{
    std::string cpp = "extern const unsigned char " + name + "[] = {";

    // Twenty values a line keeps the file readable in an editor
    for (size_t i = 0; i < bytes.size(); i++)
    {
        char value[8];
        std::snprintf(value, sizeof value, "%u,", unsigned(bytes[i]));
        cpp += (i % 20 == 0 ? "\n    " : "") + std::string(value);
    }
    cpp += "\n    0\n};\n";

    cpp += "extern const unsigned " + name + "_size = " + std::to_string(bytes.size()) + ";\n";
    return cpp;
}
