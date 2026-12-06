#include "editor/canvas/view_3d/view_3d_renderer.h"

#include "duality/nodes/tree/scene_stage.h" // DL_GEOMETRY_WORDS, DL_GEOMETRY_CALLS

#include <algorithm>
#include <cstring>
#include <cmath>
#include <thread>

namespace {

bool sameState(const ThreeDState &a, const ThreeDState &b)
{
    return a.control == b.control && a.clearColor == b.clearColor && a.clearDepth == b.clearDepth &&
           a.alphaTestReference == b.alphaTestReference && a.fogColor == b.fogColor && a.fogOffset == b.fogOffset &&
           std::memcmp(a.toonTable, b.toonTable, sizeof a.toonTable) == 0 &&
           std::memcmp(a.fogTable, b.fogTable, sizeof a.fogTable) == 0 &&
           std::memcmp(a.edgeColors, b.edgeColors, sizeof a.edgeColors) == 0;
}

uint32_t eightBits(int six) { return uint32_t(six << 2 | six >> 4); }

} // namespace

View3DRenderer::View3DRenderer()
    : words_(DL_GEOMETRY_WORDS), calls_(DL_GEOMETRY_CALLS),
      list_(std::make_unique<GeometryList>(words_.data(), int(words_.size()), calls_.data(), int(calls_.size()))),
      owners_(DL_GEOMETRY_CALLS, nullptr), threads_(int(std::clamp(std::thread::hardware_concurrency(), 1u, 16u)))
{
    rendering_.setThreads(threads_);
}

void View3DRenderer::setThreads(int threads)
{
    threads_ = std::max(threads, 1);
    rendering_.setThreads(threads_);
}

bool View3DRenderer::render(const Node &root, const renderer_3d::ViewPoint &view, int width, int height,
                            const uint8_t *textureMemory, const uint16_t *texturePalettes,
                            const std::vector<const Node *> &outlined, uint32_t outlineColour,
                            const std::vector<ViewLine> &lines)
{
    width = std::max(width, 1);
    height = std::max(height, 1);
    list_->clear();
    std::fill(owners_.begin(), owners_.end(), nullptr);
    ThreeDState state;
    const renderer_3d::Frame3D frame = renderer_3d::build(
        root, *list_, state, &view, renderer_3d::CallOwners{owners_.data(), int(owners_.size())});
    // The editor's background shows where nothing is drawn.
    state.clearColor &= ~(uint32_t(31) << 16);
    state.control = uint16_t(state.control & ~gx_control::REAR_PLANE_BITMAP);
    GxSwap swap;
    swap.wBuffer = frame.wBuffer;
    list_->finish(swap);
    state.geometry = list_.get();

    // The same as last time? Then so is the picture.
    std::vector<const uint32_t *> calls;
    for (int i = 1; i < list_->segmentCount(); i += 2)
        calls.push_back(list_->segment(i).words);
    const bool same = drawn_ && width == width_ && height == height_ && sameState(state, lastState_) &&
                      outlined == lastOutlined_ && lines == lastLines_ && calls == lastCalls_ &&
                      lastWords_.size() == size_t(list_->wordCount()) &&
                      std::equal(lastWords_.begin(), lastWords_.end(), list_->words());
    if (same)
        return false;
    lastWords_.assign(list_->words(), list_->words() + list_->wordCount());
    lastCalls_ = std::move(calls);
    lastOutlined_ = outlined;
    lastLines_ = lines;
    lastState_ = state;
    drawn_ = true;
    view_ = view;
    wBuffer_ = frame.wBuffer;

    if (width != width_ || height != height_)
    {
        width_ = width;
        height_ = height;
        rendering_.setSize(width, height);
        pixels_.assign(size_t(width) * size_t(height), 0);
    }
    geometry_.setScreenSize(width, height);
    geometry_.run(*list_);
    polygons_ = geometry_.polygons().polygonCount;
    rendering_.render(geometry_.polygons(), state, textureMemory, texturePalettes);

    const ThreeDPixel *picture = rendering_.picture();
    // Which calls draw an outlined node, looked up once per call rather than per pixel.
    std::vector<uint8_t> callOutlined(owners_.size(), 0);
    for (size_t c = 0; c < owners_.size(); c++)
        callOutlined[c] = owners_[c] && std::find(outlined.begin(), outlined.end(), owners_[c]) != outlined.end();
    auto isOutlined = [&](int x, int y) {
        const uint16_t source = picture[size_t(y) * size_t(width) + size_t(x)].source;
        return source < callOutlined.size() && callOutlined[source];
    };
    auto convertRows = [&](int first, int end) {
        for (int y = first; y < end; y++)
            for (int x = 0; x < width; x++)
            {
                const ThreeDPixel &p = picture[size_t(y) * size_t(width) + size_t(x)];
                uint32_t argb = uint32_t(p.alpha * 255 / 31) << 24 | eightBits(p.r) << 16 | eightBits(p.g) << 8 |
                                eightBits(p.b);
                if (!outlined.empty() && isOutlined(x, y))
                {
                    const bool edge = x == 0 || y == 0 || x == width - 1 || y == height - 1 ||
                                      !isOutlined(x - 1, y) || !isOutlined(x + 1, y) || !isOutlined(x, y - 1) ||
                                      !isOutlined(x, y + 1);
                    if (edge)
                        argb = outlineColour;
                }
                pixels_[size_t(y) * size_t(width) + size_t(x)] = argb;
            }
        for (const ViewLine &line : lines) // then the lines, over the rows just written
            drawLine(line, first, end);
    };
    // In bands, like the rendering engine (each thread writes its own rows).
    const int bands = std::min(threads_, height);
    std::vector<std::thread> threads;
    for (int k = 1; k < bands; k++)
        threads.emplace_back(convertRows, height * k / bands, height * (k + 1) / bands);
    convertRows(0, height / bands);
    for (std::thread &t : threads)
        t.join();
    return true;
}

float View3DRenderer::depthAt(int x, int y) const
{
    if (x < 0 || y < 0 || x >= width_ || y >= height_)
        return INFINITY;
    const ThreeDPixel &p = rendering_.pixel(x, y);
    if (p.alpha == 0)
        return INFINITY;
    const float n = float(view_.zNear.raw()) / 4096.0f, f = float(view_.zFar.raw()) / 4096.0f;
    if (wBuffer_ && !view_.orthographic)
        return float(p.depth) / 4096.0f; // w is the distance (20.12)
    // The geometry engine's ((z / w) * 0x4000 + 0x3FFF) * 0x200, back to z / w.
    const float ndc = (float(p.depth) / 512.0f - float(0x3FFF)) / float(0x4000);
    if (view_.orthographic)
        return (ndc * (f - n) + f + n) / 2;
    const float below = (f + n) - ndc * (f - n);
    return below > 0 ? 2 * f * n / below : INFINITY;
}

// A distance in front of the eye in the depth buffer's units (depthAt's inverse): the geometry
// engine's ((z / w) * 0x4000 + 0x3FFF) * 0x200, or w (20.12) with the W-buffer.
float View3DRenderer::bufferDepth(float distance) const
{
    if (wBuffer_ && !view_.orthographic)
        return distance * 4096.0f;
    const float n = float(view_.zNear.raw()) / 4096.0f, f = float(view_.zFar.raw()) / 4096.0f;
    const float ndc = view_.orthographic ? (2 * distance - f - n) / (f - n)
                                         : (f + n) / (f - n) - 2 * f * n / ((f - n) * distance);
    return (ndc * float(0x4000) + float(0x3FFF)) * 512.0f;
}

// One pixel of a line: blended over the picture where nothing drawn there is nearer. The depth
// buffer holds z / w in 14 bits' steps (0x200 here): a line counts as in front of a surface only
// when it is nearer by more than a few of those steps (coplanar lines, like the grid on a floor at
// y = 0, are hidden; a negative tolerance shows them). A hidden pixel is drawn at the line's
// `behindAlpha`. `alpha` 0..256. Integer maths: this runs for every pixel of every line.
void View3DRenderer::plotLine(int x, int y, int64_t depth, int64_t tolerance, const ViewLine &line, int alpha,
                              int rowFirst, int rowEnd)
{
    if (x < 0 || y < rowFirst || x >= width_ || y >= rowEnd || alpha <= 0)
        return;
    const ThreeDPixel &p = rendering_.pixel(x, y);
    if (p.alpha != 0 && depth >= int64_t(p.depth) - tolerance)
    {
        alpha = int(float(alpha) * line.behindAlpha);
        if (alpha <= 0)
            return;
    }
    const uint32_t rgb = line.rgb;
    uint32_t &dst = pixels_[size_t(y) * size_t(width_) + size_t(x)];
    const uint32_t ws = uint32_t(alpha) * 255, wd = (dst >> 24) * uint32_t(256 - alpha); // weights, x 256
    const uint32_t w = ws + wd;
    auto channel = [&](int shift) {
        return (((rgb >> shift) & 0xFF) * ws + ((dst >> shift) & 0xFF) * wd) / w << shift;
    };
    dst = (w / 256) << 24 | channel(16) | channel(8) | channel(0);
}

// Antialiased (Xiaolin Wu's way: each step along the long axis covers two pixels across it, by how
// near the line passes). In the Z-buffer z / w is linear on the screen, so the buffer depth is
// interpolated as is; the W-buffer's w through 1 / w.
void View3DRenderer::drawLine(const ViewLine &l, int rowFirst, int rowEnd)
{
    const float dx = l.x1 - l.x0, dy = l.y1 - l.y0;
    const bool steep = std::fabs(dy) > std::fabs(dx);
    const float length = std::max(std::fabs(dx), std::fabs(dy));
    if (length < 0.5f || l.depth0 <= 0 || l.depth1 <= 0 || (l.alpha0 <= 0 && l.alpha1 <= 0))
        return;
    const bool wDepth = wBuffer_ && !view_.orthographic;
    const float b0 = bufferDepth(l.depth0), b1 = bufferDepth(l.depth1);
    // Only the part on the picture, in this band's rows (Liang-Barsky): a line cut at the near plane can
    // end far outside it, and every band's thread draws every line.
    float tIn = 0, tOut = 1;
    auto clip = [&](float p, float q) { // the part where p t <= q
        if (p == 0)
            return q >= 0;
        const float r = q / p;
        if (p < 0)
            tIn = std::max(tIn, r);
        else
            tOut = std::min(tOut, r);
        return tIn <= tOut;
    };
    if (!clip(-dx, l.x0 + 1) || !clip(dx, float(width_) + 1 - l.x0) || !clip(-dy, l.y0 - float(rowFirst) + 2) ||
        !clip(dy, float(rowEnd) + 1 - l.y0))
        return;
    const int first = int(std::floor(tIn * length)), last = int(std::ceil(tOut * length));
    const int steps = int(std::ceil(length));
    for (int i = std::max(first, 0); i <= std::min(last, steps); i++)
    {
        const float t = float(i) / float(steps);
        const float x = l.x0 + dx * t, y = l.y0 + dy * t;
        const float buffer = wDepth ? 4096.0f / (1.0f / l.depth0 + (1.0f / l.depth1 - 1.0f / l.depth0) * t)
                                    : b0 + (b1 - b0) * t;
        const int64_t depth = int64_t(buffer);
        const int64_t tolerance = (wDepth ? int64_t(buffer / 500) : 4 * 0x200) * (l.onSurfaces ? -1 : 1);
        const int alpha = int((l.alpha0 + (l.alpha1 - l.alpha0) * t) * 256.0f);
        const float across = (steep ? x : y) - 0.5f, along = (steep ? y : x) - 0.5f;
        const float base = std::floor(across), frac = across - base;
        const int a = int(std::lround(along)), b = int(base);
        const int near = int(float(alpha) * (1 - frac)), far = alpha - near;
        if (steep)
        {
            plotLine(b, a, depth, tolerance, l, near, rowFirst, rowEnd);
            plotLine(b + 1, a, depth, tolerance, l, far, rowFirst, rowEnd);
        }
        else
        {
            plotLine(a, b, depth, tolerance, l, near, rowFirst, rowEnd);
            plotLine(a, b + 1, depth, tolerance, l, far, rowFirst, rowEnd);
        }
    }
}

const Node *View3DRenderer::ownerAt(int x, int y) const
{
    if (x < 0 || y < 0 || x >= width_ || y >= height_)
        return nullptr;
    const uint16_t source = rendering_.pixel(x, y).source;
    return source < owners_.size() ? owners_[source] : nullptr;
}
