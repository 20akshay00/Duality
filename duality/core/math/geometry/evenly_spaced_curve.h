// EvenlySpacedCurve: a chain of cubic Bezier segments turned into points spaced evenly along it, so
// "where is the point d pixels along?" is one division and a blend of two neighbours.
//
// A cubic Bezier segment runs from point P0 to P3, pulled towards P1 and P2 (the handles):
//
//     B(t) = (1-t)^3 P0 + 3(1-t)^2 t P1 + 3(1-t) t^2 P2 + t^3 P3,   t from 0 to 1
//
// Equal steps in t are not equal steps along the curve (it moves faster where the handles are far
// apart), so a follower stepping t would speed up and slow down. sample() fixes that once: it walks
// each segment in small t steps (a polyline), measures the polyline, and places `count` points at
// equal distances on it. Afterwards positionAt() never sees a Bezier again.
//
// Point i of the chain has its own handles, relative to it: segment i uses P1 = points[i] +
// outHandles[i] and P2 = points[i+1] + inHandles[i+1]. Zero handles give straight lines. A closed chain
// has one more segment, from the last point back to the first (the last's out handle, the first's in
// handle), and its last sample is the first point.
//
// Works for Vector2 (pixels) and Vector3 (world units): V needs +, -, * fx12 and length().

#pragma once

#include "duality/core/math/scalar/fixed.h"

template <class V, int Capacity>
class EvenlySpacedCurve
{
public:
    static constexpr int CAPACITY = Capacity;
    static constexpr int MAX_STEPS = 64; // t steps per segment, at most

    // Samples the chain at about `interval` apart (or wider, if Capacity points don't reach). Fewer
    // than two points: the samples are the points themselves and the length is 0. `closed`: back to the
    // first point at the end.
    void sample(const V *points, const V *inHandles, const V *outHandles, int count, fx12 interval,
                bool closed = false)
    {
        count_ = 0;
        length_ = 0;
        spacing_ = 0;
        if (count <= 0)
            return;
        if (count == 1)
        {
            samples_[count_++] = points[0];
            return;
        }
        if (interval <= 0)
            interval = 1;

        // Pass 1: the polyline's length.
        fx12 total = 0;
        walk(points, inHandles, outHandles, count, closed, interval, [&](const V &a, const V &b) { total += (b - a).length(); });
        length_ = total;
        if (total == 0)
        {
            samples_[count_++] = points[0];
            return;
        }

        // As many points as `interval` asks for, rounded up, within the capacity.
        int n = (total / interval).toInt() + 2;
        if ((total / interval).raw() % fx12::ONE == 0)
            n--; // an exact fit needs no extra point
        if (n > Capacity)
            n = Capacity;
        if (n < 2)
            n = 2;
        spacing_ = total / (n - 1);

        // Pass 2: a point each time the distance walked reaches the next multiple of the spacing.
        samples_[count_++] = points[0];
        fx12 walked = 0, next = spacing_;
        walk(points, inHandles, outHandles, count, closed, interval, [&](const V &a, const V &b) {
            const fx12 edge = (b - a).length();
            while (count_ < n - 1 && edge > 0 && next <= walked + edge)
            {
                samples_[count_++] = a + (b - a) * ((next - walked) / edge);
                next += spacing_;
            }
            walked += edge;
        });
        const V end = closed ? points[0] : points[count - 1];
        while (count_ < n - 1) // rounding left one short: the end is close enough
            samples_[count_++] = end;
        samples_[count_++] = end;
    }

    int count() const { return count_; }
    const V &at(int i) const { return samples_[i]; }
    // The curve's length, measured on the polyline; 0 for fewer than two points.
    fx12 length() const { return length_; }
    // The distance between neighbouring samples.
    fx12 spacing() const { return spacing_; }

    // The point `distance` along the curve, clamped to its ends. A zero vector when empty.
    V positionAt(fx12 distance) const
    {
        if (count_ == 0)
            return V{};
        int i;
        fx12 frac;
        locate(distance, i, frac);
        if (i >= count_ - 1)
            return samples_[count_ - 1];
        return samples_[i] + (samples_[i + 1] - samples_[i]) * frac;
    }

    // The direction the curve runs at `distance`: the vector between the two samples around it (not of
    // length 1). Zero for fewer than two samples.
    V directionAt(fx12 distance) const
    {
        if (count_ < 2)
            return V{};
        int i;
        fx12 frac;
        locate(distance, i, frac);
        if (i >= count_ - 1)
            i = count_ - 2;
        return samples_[i + 1] - samples_[i];
    }

private:
    V samples_[Capacity];
    int count_ = 0;
    fx12 length_ = 0, spacing_ = 0;

    // The sample before `distance` and how far on to the next (0..1).
    void locate(fx12 distance, int &index, fx12 &frac) const
    {
        index = 0;
        frac = 0;
        if (spacing_ <= 0 || distance <= 0)
            return;
        if (distance >= length_)
        {
            index = count_ - 1;
            return;
        }
        const fx12 f = distance / spacing_;
        index = f.floorToInt();
        frac = f - fx12(index);
    }

    // Calls edge(a, b) for each piece of the polyline, in order. A segment gets one t step per
    // `interval` of its control polygon's length (an upper bound on its own), 1 to MAX_STEPS.
    template <class Edge>
    static void walk(const V *points, const V *inHandles, const V *outHandles, int count, bool closed, fx12 interval,
                     Edge edge)
    {
        const int segments = closed ? count : count - 1;
        for (int s = 0; s < segments; s++)
        {
            const int next = s + 1 < count ? s + 1 : 0; // the closing segment ends at the first point
            const V p0 = points[s], p1 = points[s] + outHandles[s];
            const V p3 = points[next], p2 = points[next] + inHandles[next];
            const fx12 hull = (p1 - p0).length() + (p2 - p1).length() + (p3 - p2).length();
            int steps = (hull / interval).toInt() + 1;
            if (steps > MAX_STEPS)
                steps = MAX_STEPS;
            V prev = p0;
            for (int k = 1; k <= steps; k++)
            {
                const fx12 t = fx12(k) / steps, u = fx12(1) - t;
                const V point = k == steps ? p3 : p0 * (u * u * u) + p1 * (3 * u * u * t) + p2 * (3 * u * t * t) + p3 * (t * t * t);
                edge(prev, point);
                prev = point;
            }
        }
    }
};
