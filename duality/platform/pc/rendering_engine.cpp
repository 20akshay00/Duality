#include "duality/platform/pc/rendering_engine.h"

#include "duality/platform/pc/texture_sampler.h"
#include "duality/render/texel_format.h"

#include <algorithm>
#include <cstdlib>

namespace {

constexpr uint32_t DEPTH_MAX = 0xFFFFFF;
constexpr int64_t ONE = 1 << 16; // the weights' and x positions' fraction: 16 bits

// POLYGON_ATTR's bits the rendering engine reads (gx_command.h, gxPolygonAttributes).
constexpr uint32_t TRANSLUCENT_DEPTH = 1u << 11, DEPTH_EQUAL = 1u << 14, FOG = 1u << 15;
int polygonMode(uint32_t attributes) { return int(attributes >> 4) & 3; }

// 5-bit colour -> 6 bits, as the DS expands it: 0 stays 0, else 2c + 1.
int expand(int c) { return c ? c * 2 + 1 : 0; }

// The weight of b (0 .. ONE) at `position` of `length` from a to b, perspective-correct: the
// screen-space fraction f becomes f wa / ((1 - f) wb + f wa). The w's are first reduced to 16
// bits (keeping their ratio), as the DS's interpolation does, which also keeps the products in
// 64 bits.
int64_t perspectiveWeight(int64_t wa, int64_t wb, int64_t position, int64_t length)
{
    if (length <= 0)
        return 0;
    if (wa <= 0 || wb <= 0) // not after clipping; linear rather than divide by nothing
        return position * ONE / length;
    int shift = 0;
    while ((std::max(wa, wb) >> shift) >= (1 << 16))
        shift++;
    wa = std::max<int64_t>(wa >> shift, 1);
    wb = std::max<int64_t>(wb >> shift, 1);
    const int64_t p = position * wa, q = (length - position) * wb + position * wa;
    return q > 0 ? (p << 16) / q : 0;
}

// num / den (den > 0) to the nearest whole number, halves up.
int nearest(int num, int den)
{
    const int q = 2 * num + den, d = 2 * den;
    return q >= 0 ? q / d : -((-q + d - 1) / d);
}

bool isTranslucent(const GxScreenPolygon &p, uint16_t control)
{
    const int alpha = int(p.attributes >> 16) & 31;
    const TexelFormat format = TexelFormat((p.textureImage >> 26) & 7);
    const bool textured = (control & gx_control::TEXTURES) && int(format) != 0;
    return (alpha > 0 && alpha < 31) ||
           (textured && (format == TexelFormat::A3I5 || format == TexelFormat::A5I3));
}

} // namespace

RenderingEngine::Fragment RenderingEngine::interpolate(const GxScreenVertex &a, const GxScreenVertex &b,
                                                       int64_t position, int64_t length)
{
    const Fragment fa{int64_t(a.depth), a.w, a.r, a.g, a.b, a.s, a.t};
    const Fragment fb{int64_t(b.depth), b.w, b.r, b.g, b.b, b.s, b.t};
    return interpolate(fa, fb, position, length);
}

RenderingEngine::Fragment RenderingEngine::interpolate(const Fragment &a, const Fragment &b, int64_t position,
                                                       int64_t length)
{
    if (length <= 0)
        return a;
    const int64_t linear = position * ONE / length; // z / w is linear on the screen
    const int64_t weight = perspectiveWeight(a.w, b.w, position, length);
    auto mix = [weight](int64_t x, int64_t y) { return x + (((y - x) * weight) >> 16); };
    Fragment f;
    f.depth = a.depth + (((b.depth - a.depth) * linear) >> 16);
    f.w = mix(a.w, b.w);
    f.r = int32_t(mix(a.r, b.r));
    f.g = int32_t(mix(a.g, b.g));
    f.b = int32_t(mix(a.b, b.b));
    f.s = int32_t(mix(a.s, b.s));
    f.t = int32_t(mix(a.t, b.t));
    return f;
}

void RenderingEngine::render(const PolygonList &list, const ThreeDState &settings, const uint8_t *textureMemory,
                             const uint16_t *texturePalettes)
{
    control_ = settings.control;
    alphaTestReference_ = settings.alphaTestReference & 31;
    for (int i = 0; i < 32; i++)
        toonTable_[i] = settings.toonTable[i];
    wBuffer_ = list.swap.wBuffer;
    textureMemory_ = textureMemory;
    texturePalettes_ = texturePalettes;

    // CLEAR_COLOR and CLEAR_DEPTH (15 bits, widened to 24 as the DS does: the far value 0x7FFF
    // becomes 0xFFFFFF).
    const uint32_t c = settings.clearColor;
    const uint32_t d = settings.clearDepth & 0x7FFF;
    ThreeDPixel clear;
    clear.r = uint8_t(expand(int(c & 31)));
    clear.g = uint8_t(expand(int((c >> 5) & 31)));
    clear.b = uint8_t(expand(int((c >> 10) & 31)));
    clear.fog = (c >> 15) & 1;
    clear.alpha = uint8_t((c >> 16) & 31);
    clear.opaqueId = uint8_t((c >> 24) & 63);
    clear.depth = d * 0x200 + ((d + 1) >> 15) * 0x1FF;
    std::fill(picture_.begin(), picture_.end(), clear);

    // The order: opaque polygons, then translucent ones; each group by its lowest point on the
    // screen, then its highest (translucent ones in list order when sorting is manual).
    struct Ordered
    {
        int index, top, bottom;
        bool translucent;
    };
    static Ordered order[GX_MAX_POLYGONS];
    int lineCounts[HEIGHT] = {};
    for (int i = 0; i < list.polygonCount; i++)
    {
        const GxScreenPolygon &p = list.polygons[i];
        int top = HEIGHT * 2, bottom = -1;
        for (int k = 0; k < p.vertexCount; k++)
        {
            top = std::min(top, int(list.vertices[p.vertices[k]].y));
            bottom = std::max(bottom, int(list.vertices[p.vertices[k]].y));
        }
        order[i] = {i, top, bottom, isTranslucent(p, control_)};
        if (polygonMode(p.attributes) != 3)
            for (int y = std::max(top, 0); y < std::min(std::max(bottom, top + 1), HEIGHT); y++)
                lineCounts[y]++;
    }
    busiestLine_ = *std::max_element(lineCounts, lineCounts + HEIGHT);
    const bool manual = list.swap.manualSort;
    std::stable_sort(order, order + list.polygonCount, [manual](const Ordered &a, const Ordered &b) {
        if (a.translucent != b.translucent)
            return !a.translucent;
        if (a.translucent && manual)
            return false;
        return a.bottom != b.bottom ? a.bottom < b.bottom : a.top < b.top;
    });
    for (int i = 0; i < list.polygonCount; i++)
        drawPolygon(list, list.polygons[order[i].index]);
    if (control_ & gx_control::FOG)
        applyFog(settings);
}

// Fog (GBATEK "DS 3D Toon, Edge, Fog, Alpha-Blending, Anti-Aliasing"): pixels whose fog flag is
// set move towards FOG_COLOR by a density looked up from their depth's top 15 bits. Boundary n
// is FOG_OFFSET + FOG_STEP (n + 1), FOG_STEP = 0x400 >> shift; densities are interpolated
// between boundaries, held before the first and past the last; 127 counts as 128.
// (Not modelled: the glitch GBATEK notes, fog alpha taken as 31 before the first boundary.)
void RenderingEngine::applyFog(const ThreeDState &settings)
{
    const int shift = (control_ >> 8) & 15;
    const int32_t step = shift > 10 ? 0 : 0x400 >> shift;
    const int32_t offset = settings.fogOffset & 0x7FFF;
    const uint32_t c = settings.fogColor;
    const int fr = expand(int(c & 31)), fg = expand(int((c >> 5) & 31)), fb = expand(int((c >> 10) & 31));
    const int fa = int((c >> 16) & 31);
    const bool alphaOnly = control_ & gx_control::FOG_ALPHA_ONLY;
    auto density = [&](int i) { int d = settings.fogTable[i] & 127; return d == 127 ? 128 : d; };
    for (ThreeDPixel &p : picture_)
    {
        if (!p.fog)
            continue;
        const int32_t depth = int32_t(p.depth >> 9);
        int d;
        if (step == 0 || depth < offset + step)
            d = density(0);
        else if (depth >= offset + step * 32)
            d = density(31);
        else
        {
            const int32_t n = (depth - offset - step) / step; // boundary n <= depth < boundary n + 1
            const int32_t into = depth - (offset + step * (n + 1));
            d = density(n) + (density(n + 1) - density(n)) * into / step;
        }
        if (!alphaOnly)
        {
            p.r = uint8_t((fr * d + p.r * (128 - d)) >> 7);
            p.g = uint8_t((fg * d + p.g * (128 - d)) >> 7);
            p.b = uint8_t((fb * d + p.b * (128 - d)) >> 7);
        }
        p.alpha = uint8_t((fa * d + p.alpha * (128 - d)) >> 7);
    }
}

void RenderingEngine::drawPolygon(const PolygonList &list, const GxScreenPolygon &polygon)
{
    PolygonStyle style;
    style.attributes = polygon.attributes;
    style.textureImage = polygon.textureImage;
    style.paletteBase = polygon.paletteBase;
    style.alpha = int(polygon.attributes >> 16) & 31;
    style.id = int(polygon.attributes >> 24) & 63;
    style.textured = (control_ & gx_control::TEXTURES) && ((polygon.textureImage >> 26) & 7) != 0;
    if (polygonMode(polygon.attributes) == 3)
        return; // shadow polygons: 3D-10

    const int n = polygon.vertexCount;
    const GxScreenVertex *v[GX_MAX_POLYGON_VERTICES];
    int64_t area = 0; // twice the signed area (shoelace)
    for (int k = 0; k < n; k++)
        v[k] = &list.vertices[polygon.vertices[k]];
    for (int k = 0; k < n; k++)
    {
        const GxScreenVertex &a = *v[k], &b = *v[(k + 1) % n];
        area += int64_t(a.x) * b.y - int64_t(b.x) * a.y;
    }
    // Wireframe (alpha 0) and polygons with no area (GBATEK: lines "are rendered always"): the
    // edges, solid.
    if (style.alpha == 0 || area == 0 || n < 3)
    {
        if (style.alpha == 0)
            style.alpha = 31;
        for (int k = 0; k < n; k++)
            drawLine(*v[k], *v[(k + 1) % n], style);
        return;
    }

    int top = HEIGHT, bottom = 0;
    for (int k = 0; k < n; k++)
    {
        top = std::min(top, int(v[k]->y));
        bottom = std::max(bottom, int(v[k]->y));
    }
    for (int y = std::max(top, 0); y < std::min(bottom, HEIGHT); y++)
    {
        // Where the line through the pixel centres (y + 1/2, in half pixels 2y + 1) crosses the
        // edges: the leftmost and rightmost crossing bound the span (convex polygons have two).
        const int64_t centre2 = 2 * int64_t(y) + 1;
        int64_t leftX = 0, rightX = 0;
        Fragment left, right;
        int crossings = 0;
        for (int k = 0; k < n; k++)
        {
            const GxScreenVertex &a = *v[k], &b = *v[(k + 1) % n];
            if (a.y == b.y || centre2 <= 2 * int64_t(std::min(a.y, b.y)) || centre2 >= 2 * int64_t(std::max(a.y, b.y)))
                continue;
            int64_t position = centre2 - 2 * int64_t(a.y), length = 2 * (int64_t(b.y) - a.y);
            if (length < 0)
            {
                position = -position;
                length = -length;
            }
            const int64_t x = int64_t(a.x) * ONE + (int64_t(b.x) - a.x) * ONE * position / length;
            const Fragment f = interpolate(a, b, position, length);
            if (crossings == 0 || x < leftX)
            {
                leftX = x;
                left = f;
            }
            if (crossings == 0 || x > rightX)
            {
                rightX = x;
                right = f;
            }
            crossings++;
        }
        if (crossings < 2 || rightX <= leftX)
            continue;
        // Pixels whose centre x + 1/2 lies in [leftX, rightX).
        const int first = std::max(0, int((leftX - ONE / 2 + ONE - 1) >> 16));
        const int end = std::min(WIDTH, int((rightX - ONE / 2 + ONE - 1) >> 16));
        for (int x = first; x < end; x++)
            plot(x, y, interpolate(left, right, int64_t(x) * ONE + ONE / 2 - leftX, rightX - leftX), style);
    }
}

void RenderingEngine::drawLine(const GxScreenVertex &a, const GxScreenVertex &b, const PolygonStyle &style)
{
    // The far edges sit one past the last pixel: their line is drawn in the last one.
    auto inside = [](int value, int size) { return std::min(value, size - 1); };
    const int dx = b.x - a.x, dy = b.y - a.y;
    const int steps = std::max(std::abs(dx), std::abs(dy));
    for (int i = 0; i <= steps; i++)
    {
        const int x = steps ? a.x + nearest(dx * i, steps) : a.x;
        const int y = steps ? a.y + nearest(dy * i, steps) : a.y;
        plot(inside(x, WIDTH), inside(y, HEIGHT), interpolate(a, b, i, steps), style);
    }
}

void RenderingEngine::plot(int x, int y, const Fragment &f, const PolygonStyle &style)
{
    if (x < 0 || y < 0 || x >= WIDTH || y >= HEIGHT)
        return;
    ThreeDPixel &p = picture_[size_t(y * WIDTH + x)];

    // Depth test: "less", or "equal" within 0x200 (the hardware's margin is not documented).
    const uint32_t depth = uint32_t(std::clamp<int64_t>(wBuffer_ ? f.w : f.depth, 0, DEPTH_MAX));
    if (style.attributes & DEPTH_EQUAL ? std::abs(int64_t(depth) - int64_t(p.depth)) > 0x200 : depth >= p.depth)
        return;

    // Colour: the vertex colour, with the texel by the polygon's mode.
    int vr = std::clamp(f.r, 0, 63), vg = std::clamp(f.g, 0, 63), vb = std::clamp(f.b, 0, 63);
    // Toon / highlight (mode 2): the vertex red picks a toon table entry. Toon: the entry replaces the
    // vertex colour. Highlight: the vertex red multiplies all three channels and the entry is added
    // after (melonDS's reading; GBATEK says the entry multiplies too: docs/3d.html 5g, to check on a DS).
    int addR = 0, addG = 0, addB = 0;
    if (polygonMode(style.attributes) == 2)
    {
        const uint16_t toon = toonTable_[vr >> 1];
        const int tr = expand(toon & 31), tg = expand((toon >> 5) & 31), tb = expand((toon >> 10) & 31);
        if (control_ & gx_control::HIGHLIGHT)
        {
            vg = vb = vr;
            addR = tr, addG = tg, addB = tb;
        }
        else
            vr = tr, vg = tg, vb = tb;
    }
    int r = vr, g = vg, b = vb, alpha = style.alpha;
    if (style.textured)
    {
        const TexelSample texel = sampleTexture(style.textureImage, style.paletteBase, f.s, f.t, textureMemory_,
                                                texturePalettes_);
        if (texel.alpha == 0)
            return;
        const int tr = expand(texel.r), tg = expand(texel.g), tb = expand(texel.b), ta = texel.alpha;
        if (polygonMode(style.attributes) == 1) // decal: the texel over the vertex colour by its alpha
        {
            r = (tr * ta + vr * (31 - ta)) >> 5;
            g = (tg * ta + vg * (31 - ta)) >> 5;
            b = (tb * ta + vb * (31 - ta)) >> 5;
        }
        else // modulation (toon and highlight with the colours chosen above)
        {
            r = ((tr + 1) * (vr + 1) - 1) >> 6;
            g = ((tg + 1) * (vg + 1) - 1) >> 6;
            b = ((tb + 1) * (vb + 1) - 1) >> 6;
            alpha = ((ta + 1) * (style.alpha + 1) - 1) >> 5;
        }
    }
    r = std::min(r + addR, 63); // highlight's addition, saturated
    g = std::min(g + addG, 63);
    b = std::min(b + addB, 63);
    if (alpha == 0 || ((control_ & gx_control::ALPHA_TEST) && alpha <= alphaTestReference_))
        return;

    const bool fog = style.attributes & FOG;
    if (alpha == 31)
    {
        p.r = uint8_t(r);
        p.g = uint8_t(g);
        p.b = uint8_t(b);
        p.alpha = 31;
        p.depth = depth;
        p.opaqueId = uint8_t(style.id);
        p.translucentId = 0xFF;
        p.fog = fog;
        return;
    }
    if (p.translucentId == style.id) // one translucent polygon ID covers a pixel once
        return;
    if ((control_ & gx_control::ALPHA_BLENDING) && p.alpha > 0)
    {
        p.r = uint8_t((r * (alpha + 1) + p.r * (31 - alpha)) >> 5);
        p.g = uint8_t((g * (alpha + 1) + p.g * (31 - alpha)) >> 5);
        p.b = uint8_t((b * (alpha + 1) + p.b * (31 - alpha)) >> 5);
        p.alpha = uint8_t(std::max(alpha, int(p.alpha)));
    }
    else
    {
        p.r = uint8_t(r);
        p.g = uint8_t(g);
        p.b = uint8_t(b);
        p.alpha = uint8_t(alpha);
    }
    if (style.attributes & TRANSLUCENT_DEPTH)
        p.depth = depth;
    p.translucentId = uint8_t(style.id);
    p.fog = p.fog && fog;
}
