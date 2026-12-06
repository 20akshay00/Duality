#include "editor/widgets/editor_logo.h"

#include <algorithm>
#include <cmath>

namespace editor_logo {

namespace {

// The shape in a 64 x 64 box (as drawn on docs/editor-identity.html). Unturned and unscaled, the
// curve runs left to right through the centre, edge to edge of a circle of radius 29: an arc of
// radius 14.5 about (17.5, 32) over the top, then one about (46.5, 32) under it; pink above, cyan
// below; the eyes sit at the arcs' centres. In the rounded square the yin-yang is larger, so the
// curve ends in its corners (the corner arcs reach 34.8 from the centre).
constexpr double BOX = 64, CENTRE = 32;
constexpr double SQUARE_HALF = 29, CORNER = 15; // the rounded square: 3..61, corner radius 15
constexpr double SCALE = 34.8 / 29;
constexpr double TURN_DEGREES = 35;
constexpr double LOBE = 14.5, EYE = 4.5;
constexpr int MAX_CELLS = 32; // the pixel grid across the logo (as on docs/media/banner.svg)

struct Rgb
{
    double r, g, b;
};
// The screens' colours (the dark theme's --top and --bottom: #ff74b0, #57d4e5), toned down (saturation
// about 2/3) so the logo sits with other programs' icons.
constexpr Rgb PINK{231, 140, 179};
constexpr Rgb CYAN{110, 195, 207};

bool insideSquare(double x, double y)
{
    const double ax = std::fabs(x - CENTRE), ay = std::fabs(y - CENTRE);
    if (ax > SQUARE_HALF || ay > SQUARE_HALF)
        return false;
    const double qx = std::max(ax - (SQUARE_HALF - CORNER), 0.0), qy = std::max(ay - (SQUARE_HALF - CORNER), 0.0);
    return qx * qx + qy * qy <= CORNER * CORNER;
}

// The colour at a point of the box: true for pink (the point is inside the square).
bool pinkAt(double x, double y)
{
    const double turn = -TURN_DEGREES * 3.14159265358979323846 / 180;
    const double c = std::cos(turn), s = std::sin(turn);
    const double u = CENTRE + ((x - CENTRE) * c - (y - CENTRE) * s) / SCALE; // in the unturned yin-yang
    const double v = CENTRE + ((x - CENTRE) * s + (y - CENTRE) * c) / SCALE;
    const double left = CENTRE - LOBE, right = CENTRE + LOBE;
    auto sq = [](double a) { return a * a; };
    if (sq(u - left) + sq(v - CENTRE) <= EYE * EYE)
        return true; // pink eye in the cyan lobe
    if (sq(u - right) + sq(v - CENTRE) <= EYE * EYE)
        return false; // cyan eye in the pink lobe
    double curve = CENTRE;
    if (u >= left - LOBE && u < CENTRE)
        curve = CENTRE - std::sqrt(std::max(0.0, LOBE * LOBE - sq(u - left)));
    else if (u >= CENTRE && u <= right + LOBE)
        curve = CENTRE + std::sqrt(std::max(0.0, LOBE * LOBE - sq(u - right)));
    return v < curve;
}

} // namespace

namespace {

// The grid for a size: 32 cells where the size is a multiple of 32, else the most cells up to 32
// that divide it, so each cell is a whole number of pixels (48 -> 24 cells of 2, 40 -> 20 of 2).
int gridCells(int size)
{
    for (int cells = std::min(size, MAX_CELLS); cells > 1; cells--)
        if (size % cells == 0)
            return cells;
    return std::max(size, 1);
}

} // namespace

std::vector<uint8_t> render(int size)
{
    if (size <= 0)
        return {};
    std::vector<uint8_t> out(size_t(size) * size_t(size) * 4, 0);
    const int cells = gridCells(size), cellPixels = size / cells;
    for (int cy = 0; cy < cells; cy++)
        for (int cx = 0; cx < cells; cx++)
        {
            const double x = (cx + 0.5) * BOX / cells, y = (cy + 0.5) * BOX / cells; // the cell's centre
            if (!insideSquare(x, y))
                continue;
            const Rgb &c = pinkAt(x, y) ? PINK : CYAN;
            for (int py = cy * cellPixels; py < (cy + 1) * cellPixels; py++)
                for (int px = cx * cellPixels; px < (cx + 1) * cellPixels; px++)
                {
                    uint8_t *p = &out[(size_t(py) * size_t(size) + size_t(px)) * 4];
                    p[0] = uint8_t(c.r);
                    p[1] = uint8_t(c.g);
                    p[2] = uint8_t(c.b);
                    p[3] = 255;
                }
        }
    return out;
}

} // namespace editor_logo
