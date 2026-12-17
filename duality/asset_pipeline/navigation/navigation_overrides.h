// A NavigationRegion3D's `overrides` (G12b): rectangles of cells whose flags the editor's brush forces
// after the bake. The text is the scene file's, one rectangle a line:
//
//     3 4 2 1 none      columns 3-4 of row 4: neither walk nor fly
//     10 0 1 6 fly      column 10, rows 0-5: fly only
//
// Later lines win where rectangles overlap. The brush keeps a forced value per cell and writes the
// fewest rectangles it finds (cellsToOverrides), so painting and erasing give tidy text.

#pragma once

#include <cstdint>
#include <string>
#include <vector>

struct NavigationOverride
{
    int column = 0, row = 0, columns = 1, rows = 1;
    uint8_t flags = 0; // nav_cell::WALKABLE / FLYABLE
};

// Reads the text; false with `error` set ("line 2: ...") on a line it can't read.
bool parseOverrides(const char *text, std::vector<NavigationOverride> &out, std::string &error);
std::string formatOverrides(const std::vector<NavigationOverride> &overrides);

// A per-cell view for the brush: NOT_FORCED where nothing is forced, else the forced flags. `width` x
// `height` cells, row by row.
constexpr int NOT_FORCED = -1;
std::vector<int> overridesToCells(const std::vector<NavigationOverride> &overrides, int width, int height);
// Back to rectangles: greedy, row by row, each grown right then down over cells with the same value.
std::vector<NavigationOverride> cellsToOverrides(const std::vector<int> &cells, int width, int height);
