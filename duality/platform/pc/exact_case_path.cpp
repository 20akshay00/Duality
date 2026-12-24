#include "duality/platform/pc/exact_case_path.h"

#include <algorithm>
#include <string>

namespace fs = std::filesystem;

std::optional<fs::path> exactCasePath(const fs::path &root, const char *path)
{
    fs::path at = root;
    const std::u8string whole(reinterpret_cast<const char8_t *>(path));
    for (size_t start = 0; start < whole.size();)
    {
        const size_t end = std::min(whole.find(u8'/', start), whole.size());
        const std::u8string part = whole.substr(start, end - start);
        start = end + 1;
        if (part.empty())
            continue;
        bool found = false;
        std::error_code ec;
        for (fs::directory_iterator it(at, ec), last; !ec && it != last && !found; it.increment(ec))
            found = it->path().filename().u8string() == part;
        if (!found)
            return std::nullopt;
        at /= fs::path(part);
    }
    return at;
}
