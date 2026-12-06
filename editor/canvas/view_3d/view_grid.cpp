#include "editor/canvas/view_3d/view_grid.h"

#include <algorithm>
#include <cmath>

std::vector<ViewLine> viewGridLines(const OrbitCamera &camera, float width, float height)
{
    std::vector<ViewLine> out;
    const float step = camera.distance < 40 ? 1.0f : 10.0f;
    const int lines = std::clamp(int(std::max(camera.distance * 3.0f, 10.0f) / step), 10, 60);
    // Centred under the pivot, on the ground (y = 0), fading out towards `reach`.
    const float cx = std::round(camera.pivot.x / step) * step, cz = std::round(camera.pivot.z / step) * step;
    const float reach = float(lines) * step;
    const Vec3f centre{camera.pivot.x, 0, camera.pivot.z};
    auto fade = [&](Vec3f p) {
        const Vec3f d = p - centre;
        return std::max(0.0f, 1.0f - std::sqrt(dot(d, d)) / reach);
    };
    // In pieces, so each piece's ends carry their own fade.
    auto add = [&](Vec3f a, Vec3f b, uint32_t rgb, float alpha) {
        constexpr int PIECES = 12;
        for (int k = 0; k < PIECES; k++)
        {
            const Vec3f p = a + (b - a) * (float(k) / PIECES), q = a + (b - a) * (float(k + 1) / PIECES);
            const float fp = fade(p), fq = fade(q);
            if (fp <= 0 && fq <= 0)
                continue;
            ViewLine l;
            if (!camera.projectLine(p, q, width, height, l.x0, l.y0, l.x1, l.y1, &l.depth0, &l.depth1))
                continue;
            l.rgb = rgb;
            l.alpha0 = alpha * fp;
            l.alpha1 = alpha * fq;
            out.push_back(l);
        }
    };
    for (int i = -lines; i <= lines; i++)
    {
        const float x = cx + float(i) * step, z = cz + float(i) * step;
        if (std::fabs(x) > 0.001f) // the axis takes x = 0
            add({x, 0, cz - reach}, {x, 0, cz + reach}, 0xa29dae,
                std::fmod(std::fabs(x), step * 10) < 0.001f ? 0.32f : 0.16f);
        if (std::fabs(z) > 0.001f)
            add({cx - reach, 0, z}, {cx + reach, 0, z}, 0xa29dae,
                std::fmod(std::fabs(z), step * 10) < 0.001f ? 0.32f : 0.16f);
    }
    // The axes through the origin, as far as the grid reaches around the pivot.
    add({cx - reach, 0, 0}, {cx + reach, 0, 0}, 0xe5484d, 0.85f);
    add({0, 0, cz - reach}, {0, 0, cz + reach}, 0x4c8df6, 0.85f);
    add({0, -reach, 0}, {0, reach, 0}, 0x6cc24a, 0.7f);
    return out;
}
