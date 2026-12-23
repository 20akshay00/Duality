#include "duality/render/3d/fog_table.h"

namespace fog_table {

namespace {
constexpr int64_t HALF_RANGE = 0x4000; // z / w = 1 is this many steps from the middle (0x3FFF)
constexpr int64_t FAR_RAW = int64_t(0x7FFFFFFF);

int32_t clampDepth(int64_t d) { return int32_t(d < 0 ? 0 : d > DEPTH_MAX ? DEPTH_MAX : d); }
} // namespace

int32_t depthAt(fx12 distance, const DepthRange &range)
{
    const int64_t d = distance.raw(), n = range.zNear.raw(), f = range.zFar.raw();
    if (range.wBuffer)
        return clampDepth(d >> 9); // w is the distance (4.12); the depth's 15 bits are its 24's top
    if (f <= n)
        return DEPTH_MAX;
    if (range.orthographic) // z / w = (2d - f - n) / (f - n)
        return clampDepth((2 * d - f - n) * HALF_RANGE / (f - n) + 0x3FFF);
    if (d <= 0)
        return 0;
    // z / w = (f + n) / (f - n) - 2fn / ((f - n) d)  (OpenGL's projection, which the DS shares)
    const int64_t numerator = (f + n) * d - 2 * f * n, denominator = (f - n) * d;
    return clampDepth(numerator * HALF_RANGE / denominator + 0x3FFF);
}

fx12 distanceAt(int32_t depth, const DepthRange &range)
{
    const int64_t n = range.zNear.raw(), f = range.zFar.raw(), z = int64_t(depth) - 0x3FFF;
    int64_t d;
    if (range.wBuffer)
        d = int64_t(depth) << 9;
    else if (f <= n)
        d = f;
    else if (range.orthographic)
        d = (z * (f - n) / HALF_RANGE + f + n) / 2;
    else
    {
        const int64_t denominator = (f + n) * HALF_RANGE - z * (f - n);
        d = denominator <= 0 ? FAR_RAW : 2 * f * n * HALF_RANGE / denominator;
    }
    return fx12::fromRaw(int32_t(d < 0 ? 0 : d > FAR_RAW ? FAR_RAW : d));
}

FogRegisters fogFor(fx12 begin, fx12 end, const DepthRange &range)
{
    FogRegisters out;
    if (end <= begin)
        end = begin + fx12::fromRaw(1);
    const int32_t first = depthAt(begin, range), last = depthAt(end, range);
    const int32_t span = last > first ? last - first : 1;
    // The finest step whose 32 boundaries still reach from `begin` to `end`.
    int shift = 0;
    while (shift < 10 && 32 * (0x400 >> (shift + 1)) >= span)
        shift++;
    const int32_t step = 0x400 >> shift;
    out.shift = uint8_t(shift);
    out.offset = uint16_t(first > step ? first - step : 0); // boundary 0 at `begin`
    const int64_t length = int64_t(end.raw()) - begin.raw();
    for (int i = 0; i < 32; i++)
    {
        const int32_t boundary = out.offset + step * (i + 1);
        const int64_t into = int64_t(distanceAt(boundary > DEPTH_MAX ? DEPTH_MAX : boundary, range).raw()) - begin.raw();
        const int64_t density = into <= 0 ? 0 : into >= length ? 127 : into * 127 / length;
        out.density[i] = uint8_t(density);
    }
    return out;
}

const FogRegisters &fogForCached(fx12 begin, fx12 end, const DepthRange &range)
{
    struct Remembered
    {
        bool filled = false;
        fx12 begin, end;
        DepthRange range;
        FogRegisters fog;
        bool matches(fx12 b, fx12 e, const DepthRange &r) const
        {
            return filled && begin == b && end == e && range.wBuffer == r.wBuffer &&
                   range.orthographic == r.orthographic && range.zNear == r.zNear && range.zFar == r.zFar;
        }
    };
    static Remembered remembered[2];
    static int older = 0; // the one replaced next
    for (Remembered &r : remembered)
        if (r.matches(begin, end, range))
            return r.fog;
    Remembered &r = remembered[older];
    older ^= 1;
    r.filled = true;
    r.begin = begin;
    r.end = end;
    r.range = range;
    r.fog = fogFor(begin, end, range);
    return r.fog;
}

} // namespace fog_table
