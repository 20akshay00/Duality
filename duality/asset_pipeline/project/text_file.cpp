#include "duality/asset_pipeline/project/text_file.h"

#include <fstream>
#include <sstream>

bool readTextFile(const std::string &path, std::string &out)
{
    std::ifstream in(path, std::ios::binary);
    if (!in)
        return false;
    std::stringstream s;
    s << in.rdbuf();
    out = s.str();
    return true;
}

void writeTextIfChanged(const std::string &path, const std::string &contents)
{
    std::string old;
    if (readTextFile(path, old) && old == contents)
        return;
    std::ofstream(path, std::ios::binary) << contents;
}
