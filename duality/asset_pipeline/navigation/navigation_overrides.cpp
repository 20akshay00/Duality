#include "duality/asset_pipeline/navigation/navigation_overrides.h"

#include "duality/core/navigation/navigation_height_grid.h"

#include <sstream>

namespace {
const char *const FLAG_NAMES[] = {"none", "walk", "fly", "both"}; // indexed by the flags
}

bool parseOverrides(const char *text, std::vector<NavigationOverride> &out, std::string &error)
{
    out.clear();
    std::istringstream lines(text ? text : "");
    std::string line;
    for (int number = 1; std::getline(lines, line); ++number)
    {
        std::istringstream words(line);
        NavigationOverride o;
        std::string flags, extra;
        if (!(words >> o.column))
            continue; // an empty line
        if (!(words >> o.row >> o.columns >> o.rows >> flags) || (words >> extra) || o.column < 0 || o.row < 0 ||
            o.columns < 1 || o.rows < 1)
        {
            error = "line " + std::to_string(number) + ": expected \"column row columns rows walk|fly|both|none\"";
            return false;
        }
        int f = 0;
        while (f < 4 && flags != FLAG_NAMES[f])
            ++f;
        if (f == 4)
        {
            error = "line " + std::to_string(number) + ": '" + flags + "' is not walk, fly, both or none";
            return false;
        }
        o.flags = uint8_t(f);
        out.push_back(o);
    }
    return true;
}

std::string formatOverrides(const std::vector<NavigationOverride> &overrides)
{
    std::string text;
    for (const NavigationOverride &o : overrides)
    {
        if (!text.empty())
            text += "\n";
        text += std::to_string(o.column) + " " + std::to_string(o.row) + " " + std::to_string(o.columns) + " " +
                std::to_string(o.rows) + " " + FLAG_NAMES[o.flags & nav_cell::BAKED];
    }
    return text;
}

std::vector<int> overridesToCells(const std::vector<NavigationOverride> &overrides, int width, int height)
{
    std::vector<int> cells(size_t(width) * size_t(height), NOT_FORCED);
    for (const NavigationOverride &o : overrides)
        for (int y = o.row; y < o.row + o.rows && y < height; ++y)
            for (int x = o.column; x < o.column + o.columns && x < width; ++x)
                cells[size_t(y) * size_t(width) + size_t(x)] = o.flags;
    return cells;
}

std::vector<NavigationOverride> cellsToOverrides(const std::vector<int> &cells, int width, int height)
{
    std::vector<NavigationOverride> out;
    std::vector<bool> taken(cells.size(), false);
    auto at = [&](int x, int y) { return size_t(y) * size_t(width) + size_t(x); };
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
        {
            const int v = cells[at(x, y)];
            if (v == NOT_FORCED || taken[at(x, y)])
                continue;
            int w = 1;
            while (x + w < width && cells[at(x + w, y)] == v && !taken[at(x + w, y)])
                ++w;
            int h = 1;
            for (bool grows = true; grows && y + h < height; h += grows)
                for (int i = 0; i < w; ++i)
                    if (cells[at(x + i, y + h)] != v || taken[at(x + i, y + h)])
                    {
                        grows = false;
                        break;
                    }
            for (int j = 0; j < h; ++j)
                for (int i = 0; i < w; ++i)
                    taken[at(x + i, y + j)] = true;
            out.push_back({x, y, w, h, uint8_t(v)});
        }
    return out;
}
