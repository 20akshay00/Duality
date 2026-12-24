#include "duality/platform/pc/ds_display/rendering_engine.h"

#include "duality/platform/pc/ds_display/texture_sampler.h"
#include "duality/platform/three_d/texel_format.h"
#include "duality/platform/three_d/texture_memory.h" // TEXTURE_SLOT_BYTES: the rear plane bitmap's slots

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>

namespace {

constexpr uint32_t DEPTH_MAX = 0xFFFFFF;
constexpr int64_t ONE = 1 << 16; // the weights' and x positions' fraction: 16 bits
constexpr int FULL = 31;         // a pixel's whole area (ThreeDPixel::coverage)
// More bands than threads, taken as each thread comes free (eachBand), so the threads stay busy
// when the work is uneven down the picture.
constexpr int BANDS_PER_THREAD = 4, MIN_BAND_ROWS = 16;
constexpr int EDGE_MARKED_COVERAGE = 16; // GBATEK: antialiasing makes edge-marked pixels "alpha=16 or so"

// POLYGON_ATTR's bits the rendering engine reads (gx_command.h, gxPolygonAttributes).
constexpr uint32_t TRANSLUCENT_DEPTH = 1u << 11, DEPTH_EQUAL = 1u << 14, FOG = 1u << 15;
int polygonMode(uint32_t attributes) { return int(attributes >> 4) & 3; }

// 5-bit colour -> 6 bits, as the DS expands it: 0 stays 0, else 2c + 1.
int expand(int c) { return c ? c * 2 + 1 : 0; }

// A 15-bit depth (CLEAR_DEPTH, the rear plane bitmap) widened to 24 bits as the DS does: the far
// value 0x7FFF becomes 0xFFFFFF.
uint32_t widenDepth(uint32_t d)
{
    d &= 0x7FFF;
    return d * 0x200 + ((d + 1) >> 15) * 0x1FF;
}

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

// --- Antialiasing's coverage: the area of a pixel inside a convex polygon ---------------------

struct Point
{
    double x, y;
};

// The part of `in` (n points) on the side of the line x = c (axis 0) or y = c (axis 1) where the
// coordinate is >= c (keepAbove) or <= c; written to `out`, its count returned.
int clipToLine(const Point *in, int n, Point *out, int axis, double c, bool keepAbove)
{
    auto value = [axis](const Point &p) { return axis == 0 ? p.x : p.y; };
    auto inside = [&](const Point &p) { return keepAbove ? value(p) >= c : value(p) <= c; };
    int m = 0;
    for (int i = 0; i < n; i++)
    {
        const Point &a = in[i], &b = in[(i + 1) % n];
        if (inside(a))
            out[m++] = a;
        if (inside(a) != inside(b))
        {
            const double t = (c - value(a)) / (value(b) - value(a));
            out[m++] = {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t};
        }
    }
    return m;
}

double area(const Point *p, int n)
{
    double twice = 0;
    for (int i = 0; i < n; i++)
        twice += p[i].x * p[(i + 1) % n].y - p[(i + 1) % n].x * p[i].y;
    return std::abs(twice) / 2;
}

// Up to the polygon's 10 corners, each clip adds at most one.
constexpr int MAX_CLIPPED = GX_MAX_POLYGON_VERTICES + 8;

// The polygon `p` (n points) cut to the rectangle [x0, x1] x [y0, y1]; its count.
int clipToRectangle(const Point *p, int n, double x0, double y0, double x1, double y1, Point *out)
{
    Point a[MAX_CLIPPED], b[MAX_CLIPPED];
    n = clipToLine(p, n, a, 0, x0, true);
    n = clipToLine(a, n, b, 0, x1, false);
    n = clipToLine(b, n, a, 1, y0, true);
    n = clipToLine(a, n, out, 1, y1, false);
    return n;
}

// The convex polygon `p`'s extent [lo, hi] along the line y = h; false where it doesn't reach it.
bool extentAt(const Point *p, int n, double h, double &lo, double &hi)
{
    bool found = false;
    for (int i = 0; i < n; i++)
    {
        const Point &a = p[i], &b = p[(i + 1) % n];
        if (std::min(a.y, b.y) > h || std::max(a.y, b.y) < h)
            continue;
        const double x0 = a.y == b.y ? a.x : a.x + (b.x - a.x) * (h - a.y) / (b.y - a.y);
        const double x1 = a.y == b.y ? b.x : x0;
        lo = found ? std::min({lo, x0, x1}) : std::min(x0, x1);
        hi = found ? std::max({hi, x0, x1}) : std::max(x0, x1);
        found = true;
    }
    return found;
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
    position = std::clamp<int64_t>(position, 0, length); // antialiased pixels just outside: the edge's values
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

void RenderingEngine::setSize(int width, int height)
{
    width_ = width < 1 ? 1 : width;
    height_ = height < 1 ? 1 : height;
    const size_t pixels = size_t(width_) * size_t(height_);
    picture_.assign(pixels, ThreeDPixel{});
    beneath_.assign(pixels, ThreeDPixel{});
    shadowMarks_.assign(pixels, 0);
    lineCounts_.assign(size_t(height_), 0);
    bands_.clear(); // remade for the new size
}

template <typename Work> void RenderingEngine::eachBand(Work work)
{
    if (bands_.size() == 1)
    {
        work(bands_[0]);
        return;
    }
    // Each thread takes the next band left until none is: a crowded band (the ground under a
    // scenery's sky) no longer holds up the threads that finished theirs.
    std::atomic<int> next{0};
    const int count = int(bands_.size());
    workers().run(std::min(threads_, count), [&](int) {
        for (int i = next++; i < count; i = next++)
            work(bands_[size_t(i)]);
    });
}

BandWorkers &RenderingEngine::workers()
{
    if (!workers_)
        workers_ = std::make_unique<BandWorkers>();
    return *workers_;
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

    // The bands: equal heights, BANDS_PER_THREAD for each thread where they keep MIN_BAND_ROWS rows
    // (a band also works out the rows above and below it), one with one thread.
    const int count = threads_ == 1 ? 1
                                    : std::clamp(std::min(threads_ * BANDS_PER_THREAD, height_ / MIN_BAND_ROWS),
                                                 std::min(threads_, height_), height_);
    if (int(bands_.size()) != count)
    {
        bands_.assign(size_t(count), Band{});
        for (int k = 0; k < count; k++)
        {
            Band &b = bands_[size_t(k)];
            b.first = height_ * k / count;
            b.end = height_ * (k + 1) / count;
            const int rows = b.end - b.first + 2;
            b.spans.assign(size_t(rows), Span{});
            b.coverage.assign(size_t(rows) * size_t(width_), 0);
        }
    }

    // The rear plane's (register) pixel.
    const uint32_t c = settings.clearColor;
    ThreeDPixel clearPixel;
    clearPixel.r = uint8_t(expand(int(c & 31)));
    clearPixel.g = uint8_t(expand(int((c >> 5) & 31)));
    clearPixel.b = uint8_t(expand(int((c >> 10) & 31)));
    clearPixel.fog = (c >> 15) & 1;
    clearPixel.alpha = uint8_t((c >> 16) & 31);
    clearPixel.opaqueId = uint8_t((c >> 24) & 63);
    clearPixel.depth = widenDepth(settings.clearDepth);
    clearPixel_ = clearPixel;

    // The order: opaque polygons, then translucent ones; each group by its lowest point on the
    // screen, then its highest (translucent ones in list order when sorting is manual).
    struct Ordered
    {
        int index, top, bottom;
        bool translucent;
    };
    static Ordered order[GX_MAX_POLYGONS];
    std::fill(lineCounts_.begin(), lineCounts_.end(), 0);
    for (int i = 0; i < list.polygonCount; i++)
    {
        const GxScreenPolygon &p = list.polygons[i];
        int top = height_ * 2, bottom = -1;
        for (int k = 0; k < p.vertexCount; k++)
        {
            top = std::min(top, int(list.vertices[p.vertices[k]].y));
            bottom = std::max(bottom, int(list.vertices[p.vertices[k]].y));
        }
        order[i] = {i, top, bottom, isTranslucent(p, control_)};
        if (polygonMode(p.attributes) != 3)
            for (int y = std::max(top, 0); y < std::min(std::max(bottom, top + 1), height_); y++)
                lineCounts_[size_t(y)]++;
    }
    busiestLine_ = *std::max_element(lineCounts_.begin(), lineCounts_.end());
    const bool manual = list.swap.manualSort;
    std::stable_sort(order, order + list.polygonCount, [manual](const Ordered &a, const Ordered &b) {
        if (a.translucent != b.translucent)
            return !a.translucent;
        if (a.translucent && manual)
            return false;
        return a.bottom != b.bottom ? a.bottom < b.bottom : a.top < b.top;
    });
    eachBand([&](Band &band) {
        clear(settings, band.first, band.end);
        band.lastWasMask = false;
        for (int i = 0; i < list.polygonCount; i++)
            drawPolygon(list, list.polygons[order[i].index], band);
    });

    // The special passes, in melonDS's order (GBATEK gives none).
    eachBand([&](Band &band) {
        if (control_ & gx_control::EDGE_MARKING)
            markEdges(settings, band.first, band.end);
        if (control_ & gx_control::FOG)
            applyFog(settings, band.first, band.end);
        if (control_ & gx_control::ANTIALIASING)
            smoothEdges(band.first, band.end);
    });
}

// The rear plane: CLEAR_COLOR and CLEAR_DEPTH, or the bitmaps in texture slots 2 (colour) and 3
// (depth and fog), 256 x 256 halfwords each, scrolled by CLRIMAGE_OFFSET and wrapping. The polygon
// ID is CLEAR_COLOR's either way.
void RenderingEngine::clear(const ThreeDState &settings, int first, int end)
{
    const size_t from = size_t(first) * size_t(width_), to = size_t(end) * size_t(width_);
    std::fill(picture_.begin() + ptrdiff_t(from), picture_.begin() + ptrdiff_t(to), clearPixel_);
    if ((control_ & gx_control::REAR_PLANE_BITMAP) && textureMemory_)
    {
        const uint8_t *colours = textureMemory_ + 2 * TEXTURE_SLOT_BYTES;
        const uint8_t *depths = textureMemory_ + 3 * TEXTURE_SLOT_BYTES;
        const int offsetX = settings.rearPlaneOffset & 0xFF, offsetY = (settings.rearPlaneOffset >> 8) & 0xFF;
        for (int y = first; y < end; y++)
            for (int x = 0; x < width_; x++)
            {
                const int dsX = x * WIDTH / width_, dsY = y * HEIGHT / height_; // stretched (setSize)
                const size_t at = size_t(((dsY + offsetY) & 255) * 256 + ((dsX + offsetX) & 255)) * 2;
                const int colour = colours[at] | colours[at + 1] << 8;
                const int depth = depths[at] | depths[at + 1] << 8;
                ThreeDPixel &p = picture_[size_t(y * width_ + x)];
                p.r = uint8_t(expand(colour & 31));
                p.g = uint8_t(expand((colour >> 5) & 31));
                p.b = uint8_t(expand((colour >> 10) & 31));
                p.alpha = colour & 0x8000 ? 31 : 0; // one bit of alpha
                p.depth = widenDepth(uint32_t(depth));
                p.fog = depth & 0x8000;
            }
    }
    // The second layer is read only with antialiasing (plot, smoothEdges, applyFog).
    if (control_ & gx_control::ANTIALIASING)
        std::copy(picture_.begin() + ptrdiff_t(from), picture_.begin() + ptrdiff_t(to), beneath_.begin() + ptrdiff_t(from));
    std::fill(shadowMarks_.begin() + ptrdiff_t(from), shadowMarks_.begin() + ptrdiff_t(to), uint8_t(0));
}

// Edge marking (GBATEK "DS 3D Toon, Edge, Fog, Alpha-Blending, Anti-Aliasing"): a pixel on an opaque
// polygon's edge takes EDGE_COLOR[id / 8] when one of its four side neighbours has another opaque
// polygon ID and is further away (off the screen: the rear plane's ID and depth). Drawn as is, over
// any translucent pixel there. With antialiasing, a marked pixel is half covered.
void RenderingEngine::markEdges(const ThreeDState &settings, int first, int end)
{
    const bool smoothing = control_ & gx_control::ANTIALIASING;
    for (int y = first; y < end; y++) // (reads the rows beside: their IDs and depths, which no pass changes)
        for (int x = 0; x < width_; x++)
        {
            ThreeDPixel &p = picture_[size_t(y * width_ + x)];
            if (!p.edge)
                continue;
            bool marked = false;
            const int around[4][2] = {{x - 1, y}, {x + 1, y}, {x, y - 1}, {x, y + 1}};
            for (const auto &n : around)
            {
                const bool onScreen = n[0] >= 0 && n[0] < width_ && n[1] >= 0 && n[1] < height_;
                const ThreeDPixel &other = onScreen ? picture_[size_t(n[1] * width_ + n[0])] : clearPixel_;
                marked = marked || (other.opaqueId != p.opaqueId && p.depth < other.depth);
            }
            if (!marked)
                continue;
            const uint16_t colour = settings.edgeColors[(p.opaqueId >> 3) & 7];
            p.r = uint8_t(expand(colour & 31));
            p.g = uint8_t(expand((colour >> 5) & 31));
            p.b = uint8_t(expand((colour >> 10) & 31));
            if (smoothing)
                p.coverage = EDGE_MARKED_COVERAGE;
        }
}

// Fog (GBATEK "DS 3D Toon, Edge, Fog, Alpha-Blending, Anti-Aliasing"): pixels whose fog flag is
// set move towards FOG_COLOR by a density looked up from their depth's top 15 bits. Boundary n
// is FOG_OFFSET + FOG_STEP (n + 1), FOG_STEP = 0x400 >> shift; densities are interpolated
// between boundaries, held before the first and past the last; 127 counts as 128. Both layers
// (antialiasing mixes them afterwards).
// (Not modelled: the glitch GBATEK notes, fog alpha taken as 31 before the first boundary.)
void RenderingEngine::applyFog(const ThreeDState &settings, int first, int end)
{
    const int shift = (control_ >> 8) & 15;
    const int32_t step = shift > 10 ? 0 : 0x400 >> shift;
    // step is a power of two: its divisions are shifts (rounding towards zero, as / does).
    const int stepBits = shift > 10 ? 0 : 10 - shift;
    auto overStep = [stepBits](int32_t x) { return x >= 0 ? x >> stepBits : -((-x) >> stepBits); };
    const int32_t offset = settings.fogOffset & 0x7FFF;
    const uint32_t c = settings.fogColor;
    const int fr = expand(int(c & 31)), fg = expand(int((c >> 5) & 31)), fb = expand(int((c >> 10) & 31));
    const int fa = int((c >> 16) & 31);
    const bool alphaOnly = control_ & gx_control::FOG_ALPHA_ONLY;
    auto density = [&](int i) { int d = settings.fogTable[i] & 127; return d == 127 ? 128 : d; };
    auto fogPixel = [&](ThreeDPixel &p) {
        if (!p.fog)
            return;
        const int32_t depth = int32_t(p.depth >> 9);
        int d;
        if (step == 0 || depth < offset + step)
            d = density(0);
        else if (depth >= offset + step * 32)
            d = density(31);
        else
        {
            const int32_t n = overStep(depth - offset - step); // boundary n <= depth < boundary n + 1
            const int32_t into = depth - (offset + step * (n + 1));
            d = density(n) + overStep((density(n + 1) - density(n)) * into);
        }
        if (!alphaOnly)
        {
            p.r = uint8_t((fr * d + p.r * (128 - d)) >> 7);
            p.g = uint8_t((fg * d + p.g * (128 - d)) >> 7);
            p.b = uint8_t((fb * d + p.b * (128 - d)) >> 7);
        }
        p.alpha = uint8_t((fa * d + p.alpha * (128 - d)) >> 7);
    };
    const size_t from = size_t(first) * size_t(width_), to = size_t(end) * size_t(width_);
    for (size_t i = from; i < to; i++)
        fogPixel(picture_[i]);
    if (control_ & gx_control::ANTIALIASING)
        for (size_t i = from; i < to; i++)
            fogPixel(beneath_[i]);
}

// Antialiasing's last step: each partly covered pixel mixed with what lies beneath it by the area
// covered (colour and alpha: an edge over the transparent rear plane becomes see-through).
void RenderingEngine::smoothEdges(int first, int end)
{
    for (size_t i = size_t(first) * size_t(width_); i < size_t(end) * size_t(width_); i++)
    {
        ThreeDPixel &p = picture_[i];
        if (p.coverage >= FULL)
            continue;
        const ThreeDPixel &b = beneath_[i];
        const int c = p.coverage;
        auto mix = [c](int top, int under) { return uint8_t((top * c + under * (FULL - c)) / FULL); };
        p.r = mix(p.r, b.r);
        p.g = mix(p.g, b.g);
        p.b = mix(p.b, b.b);
        p.alpha = mix(p.alpha, b.alpha);
    }
}

void RenderingEngine::drawPolygon(const PolygonList &list, const GxScreenPolygon &polygon, Band &band)
{
    PolygonStyle style;
    style.attributes = polygon.attributes;
    style.textureImage = polygon.textureImage;
    style.paletteBase = polygon.paletteBase;
    style.alpha = int(polygon.attributes >> 16) & 31;
    style.id = int(polygon.attributes >> 24) & 63;
    style.textured = (control_ & gx_control::TEXTURES) && ((polygon.textureImage >> 26) & 7) != 0;
    style.translucent = isTranslucent(polygon, control_);
    style.shadow = polygonMode(polygon.attributes) == 3;
    style.smooth = (control_ & gx_control::ANTIALIASING) && !style.translucent && !style.shadow;
    style.source = polygon.source;
    // A shadow mask starts on clear marks unless it follows another mask (one volume's parts).
    const bool mask = style.shadow && style.id == 0;
    if (mask && !band.lastWasMask) // (each band its own rows)
        std::fill(shadowMarks_.begin() + ptrdiff_t(size_t(band.first) * size_t(width_)),
                  shadowMarks_.begin() + ptrdiff_t(size_t(band.end) * size_t(width_)), uint8_t(0));
    band.lastWasMask = mask;

    const int n = polygon.vertexCount;
    const GxScreenVertex *v[GX_MAX_POLYGON_VERTICES];
    int64_t twiceArea = 0; // shoelace
    for (int k = 0; k < n; k++)
        v[k] = &list.vertices[polygon.vertices[k]];
    for (int k = 0; k < n; k++)
    {
        const GxScreenVertex &a = *v[k], &b = *v[(k + 1) % n];
        twiceArea += int64_t(a.x) * b.y - int64_t(b.x) * a.y;
    }
    // Wireframe (alpha 0) and polygons with no area (GBATEK: lines "are rendered always"): the
    // edges, solid.
    if (style.alpha == 0 || twiceArea == 0 || n < 3)
    {
        if (style.shadow)
            return;
        if (style.alpha == 0)
            style.alpha = 31;
        style.smooth = false;
        for (int k = 0; k < n; k++)
            drawLine(*v[k], *v[(k + 1) % n], style, band);
        return;
    }

    int top = height_, bottom = 0;
    for (int k = 0; k < n; k++)
    {
        top = std::min(top, int(v[k]->y));
        bottom = std::max(bottom, int(v[k]->y));
    }
    // The lines worked out: the band's, and one more above and below it (for the edge flags).
    const int firstLine = std::max(top, 0), endLine = std::min(bottom, height_);
    const int scanFirst = std::max(firstLine, band.first - 1), scanEnd = std::min(endLine, band.end + 1);
    const int drawFirst = std::max(firstLine, band.first), drawEnd = std::min(endLine, band.end);
    if (drawFirst >= drawEnd)
        return; // not in this band

    // Where the line y = centre2 / 2 (in half pixels) crosses the edges: the leftmost and rightmost
    // crossing bound a line of the polygon (convex polygons have two).
    auto cross = [&](int64_t centre2, Span &span) {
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
            if (crossings == 0 || x < span.leftX)
            {
                span.leftX = x;
                span.left = f;
            }
            if (crossings == 0 || x > span.rightX)
            {
                span.rightX = x;
                span.right = f;
            }
            crossings++;
        }
        return crossings >= 2;
    };

    // Each line's pixels. Without antialiasing: those whose centre is inside (x + 1/2 in
    // [leftX, rightX)). With it: those the polygon covers any part of, values taken at the centre
    // line (moved inside on the top and bottom lines).
    auto spanAt = [&](int y) -> Span & { return band.spans[size_t(band.scratchRow(y))]; };
    auto coverage = [&](int y, int x) -> uint8_t & {
        return band.coverage[size_t(band.scratchRow(y)) * size_t(width_) + size_t(x)];
    };
    Point corners[GX_MAX_POLYGON_VERTICES];
    for (int k = 0; k < n; k++)
        corners[k] = {double(v[k]->x), double(v[k]->y)};
    for (int y = scanFirst; y < scanEnd; y++)
    {
        Span &span = spanAt(y);
        span = Span{};
        if (!style.smooth)
        {
            if (!cross(2 * int64_t(y) + 1, span) || span.rightX <= span.leftX)
                continue;
            span.first = std::max(0, int((span.leftX - ONE / 2 + ONE - 1) >> 16));
            span.end = std::min(width_, int((span.rightX - ONE / 2 + ONE - 1) >> 16));
            continue;
        }
        const int64_t centre2 = std::clamp<int64_t>(2 * int64_t(y) + 1, 2 * int64_t(top) + 1, 2 * int64_t(bottom) - 1);
        if (!cross(centre2, span))
            continue;
        Point band[MAX_CLIPPED];
        const int m = clipToRectangle(corners, n, -1e9, y, 1e9, y + 1, band);
        if (m < 3)
            continue;
        double minX = band[0].x, maxX = band[0].x;
        for (int k = 1; k < m; k++)
        {
            minX = std::min(minX, band[k].x);
            maxX = std::max(maxX, band[k].x);
        }
        span.first = std::max(0, int(std::floor(minX)));
        span.end = std::min(width_, int(std::ceil(maxX)));
        // Pixels whose four corners are inside are fully covered (the polygon is convex): those
        // within its extent along both the line's top and bottom edges. Measuring them was most
        // of the PC host's frame; the rest are measured.
        int fullFirst = 0, fullEnd = 0;
        double topLo, topHi, bottomLo, bottomHi;
        if (extentAt(band, m, y, topLo, topHi) && extentAt(band, m, y + 1, bottomLo, bottomHi))
        {
            fullFirst = int(std::ceil(std::max(topLo, bottomLo)));
            fullEnd = int(std::floor(std::min(topHi, bottomHi)));
        }
        for (int x = span.first; x < span.end; x++)
        {
            if (x >= fullFirst && x + 1 <= fullEnd)
            {
                coverage(y, x) = uint8_t(FULL);
                continue;
            }
            Point inPixel[MAX_CLIPPED];
            const int pieces = clipToRectangle(band, m, x, y, x + 1, y + 1, inPixel);
            const double covered = pieces >= 3 ? area(inPixel, pieces) : 0;
            coverage(y, x) = uint8_t(std::lround(std::min(covered, 1.0) * FULL));
        }
    }
    // A pixel is on the polygon's edge when a side neighbour isn't drawn by it.
    auto drawn = [&](int x, int y) {
        if (y < scanFirst || y >= scanEnd || x < spanAt(y).first || x >= spanAt(y).end)
            return false;
        return !style.smooth || coverage(y, x) > 0;
    };
    for (int y = drawFirst; y < drawEnd; y++)
    {
        const Span &span = spanAt(y);
        for (int x = span.first; x < span.end; x++)
        {
            const int covered = style.smooth ? coverage(y, x) : FULL;
            if (covered == 0)
                continue;
            const bool edge = !style.translucent && !style.shadow &&
                              (!drawn(x - 1, y) || !drawn(x + 1, y) || !drawn(x, y - 1) || !drawn(x, y + 1));
            const int64_t length = span.rightX - span.leftX;
            const Fragment f = length > 0 ? interpolate(span.left, span.right, int64_t(x) * ONE + ONE / 2 - span.leftX, length)
                                          : span.left;
            plot(x, y, f, style, covered, edge);
        }
    }
}

void RenderingEngine::drawLine(const GxScreenVertex &a, const GxScreenVertex &b, const PolygonStyle &style,
                               const Band &band)
{
    // The far edges sit one past the last pixel: their line is drawn in the last one.
    auto inside = [](int value, int size) { return std::min(value, size - 1); };
    const int dx = b.x - a.x, dy = b.y - a.y;
    const int steps = std::max(std::abs(dx), std::abs(dy));
    for (int i = 0; i <= steps; i++)
    {
        const int x = steps ? a.x + nearest(dx * i, steps) : a.x;
        const int y = inside(steps ? a.y + nearest(dy * i, steps) : a.y, height_);
        if (y >= band.first && y < band.end) // the band's rows only
            plot(inside(x, width_), y, interpolate(a, b, i, steps), style, FULL, !style.translucent);
    }
}

void RenderingEngine::plot(int x, int y, const Fragment &f, const PolygonStyle &style, int coverage, bool edge)
{
    if (x < 0 || y < 0 || x >= width_ || y >= height_)
        return;
    const size_t at = size_t(y * width_ + x);
    ThreeDPixel &p = picture_[at];

    // Depth test: "less", or "equal" within 0x200 (the hardware's margin is not documented).
    const uint32_t depth = uint32_t(std::clamp<int64_t>(wBuffer_ ? f.w : f.depth, 0, DEPTH_MAX));
    auto passes = [&](uint32_t old) {
        return style.attributes & DEPTH_EQUAL ? std::abs(int64_t(depth) - int64_t(old)) <= 0x200 : depth < old;
    };
    const bool inFront = passes(p.depth);

    // Shadow volumes: the mask (ID 0) marks where it is hidden and draws nothing; a shadow polygon
    // draws only on marked pixels (clearing the mark), not on its own polygon ID.
    if (style.shadow)
    {
        if (style.id == 0)
        {
            if (!inFront)
                shadowMarks_[at] = 1;
            return;
        }
        const bool marked = shadowMarks_[at];
        shadowMarks_[at] = 0;
        if (!marked || p.opaqueId == style.id)
            return;
    }

    // An opaque polygon hidden by a partly covered (antialiased) pixel may still be the one beneath it.
    if (!inFront && !(style.smooth && p.coverage < FULL && passes(beneath_[at].depth)))
        return;

    // Colour: the vertex colour, with the texel by the polygon's mode.
    int vr = std::clamp(f.r, 0, 63), vg = std::clamp(f.g, 0, 63), vb = std::clamp(f.b, 0, 63);
    // Toon / highlight (mode 2): the vertex red picks a toon table entry. Toon: the entry replaces the
    // vertex colour. Highlight: the vertex red multiplies all three channels and the entry is added
    // after (melonDS's reading; GBATEK says the entry multiplies too: docs/learning/3d.html 5g, to check on a DS).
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
        else // modulation (toon, highlight and shadow with the colours chosen above)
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
        ThreeDPixel drawn;
        drawn.r = uint8_t(r);
        drawn.g = uint8_t(g);
        drawn.b = uint8_t(b);
        drawn.alpha = 31;
        drawn.depth = depth;
        drawn.opaqueId = uint8_t(style.id);
        drawn.fog = fog;
        drawn.source = style.source;
        if (!inFront) // beneath the antialiased pixel in front
        {
            beneath_[at] = drawn;
            return;
        }
        drawn.coverage = uint8_t(style.smooth ? coverage : FULL);
        drawn.edge = edge;
        beneath_[at] = p; // what it covers, for antialiasing
        p = drawn;
        return;
    }
    if (!inFront || p.translucentId == style.id) // one translucent polygon ID covers a pixel once
        return;
    auto blend = [&](ThreeDPixel &q) {
        if ((control_ & gx_control::ALPHA_BLENDING) && q.alpha > 0)
        {
            q.r = uint8_t((r * (alpha + 1) + q.r * (31 - alpha)) >> 5);
            q.g = uint8_t((g * (alpha + 1) + q.g * (31 - alpha)) >> 5);
            q.b = uint8_t((b * (alpha + 1) + q.b * (31 - alpha)) >> 5);
            q.alpha = uint8_t(std::max(alpha, int(q.alpha)));
        }
        else
        {
            q.r = uint8_t(r);
            q.g = uint8_t(g);
            q.b = uint8_t(b);
            q.alpha = uint8_t(alpha);
        }
        if (style.attributes & TRANSLUCENT_DEPTH)
            q.depth = depth;
        q.fog = q.fog && fog;
    };
    blend(p);
    if (p.coverage < FULL) // over an antialiased edge: over both of the colours it mixes
        blend(beneath_[at]);
    p.translucentId = uint8_t(style.id);
    p.source = style.source;
}
