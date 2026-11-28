#include "editor/app/editor_logo.h"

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

std::vector<uint8_t> render(int size)
{
    std::vector<uint8_t> out(size_t(std::max(size, 0)) * size_t(std::max(size, 0)) * 4, 0);
    constexpr int SAMPLES = 4; // per side: 16 per pixel
    const double step = BOX / size;
    for (int py = 0; py < size; py++)
        for (int px = 0; px < size; px++)
        {
            double r = 0, g = 0, b = 0;
            int covered = 0;
            for (int sy = 0; sy < SAMPLES; sy++)
                for (int sx = 0; sx < SAMPLES; sx++)
                {
                    const double x = (px + (sx + 0.5) / SAMPLES) * step, y = (py + (sy + 0.5) / SAMPLES) * step;
                    if (!insideSquare(x, y))
                        continue;
                    const Rgb &c = pinkAt(x, y) ? PINK : CYAN;
                    r += c.r;
                    g += c.g;
                    b += c.b;
                    covered++;
                }
            uint8_t *p = &out[(size_t(py) * size_t(size) + size_t(px)) * 4];
            if (covered == 0)
                continue;
            p[0] = uint8_t(std::lround(r / covered));
            p[1] = uint8_t(std::lround(g / covered));
            p[2] = uint8_t(std::lround(b / covered));
            p[3] = uint8_t(std::lround(255.0 * covered / (SAMPLES * SAMPLES)));
        }
    return out;
}

} // namespace editor_logo
