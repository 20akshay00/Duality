// How far the camera turned from one picture to the next, from the pictures alone.
//
// A picture is reduced to two profiles: the brightness of each of 64 columns, and of each of 48 rows. When the
// camera turns, the column profile slides sideways and the row profile up or down, so two short searches along
// a line find the shift, instead of one search over every shift in two directions.
//
// It follows turning for seconds, not a whole circle, and can't follow a blank wall or a blurred quick turn;
// Shift::sure says when (docs/engine-pieces-plan.md, E10d, has the measurements).

#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>

class TurnTracker
{
public:
    static constexpr int UNIT = 16; // Shift counts in sixteenths of a screen pixel

    struct Shift
    {
        int dx = 0, dy = 0; // where the camera's view moved: right and down are positive
        bool sure = false;  // false: nothing to follow; dx and dy repeat the last sure shift
    };

    // Forgets the last picture: after a change of camera.
    void restart()
    {
        started_ = false;
        last_ = {};
    }

    // The shift from the last picture to this one (256x192, 15-bit colours).
    Shift follow(const uint16_t *pixels)
    {
        Profiles now;
        measure(pixels, now);
        Shift shift = last_;
        shift.sure = false;
        if (started_)
        {
            int dx = 0, dy = 0;
            const bool sureX = slide(before_.columns, now.columns, 16, last_.dx, dx);
            const bool sureY = slide(before_.rows, now.rows, 10, last_.dy, dy);
            if (sureX && sureY)
                shift = {dx, dy, true};
        }
        before_ = now;
        started_ = true;
        last_ = shift;
        return shift;
    }

private:
    static constexpr int COLUMNS = 64, ROWS = 48, CELL = 4; // CELL: screen pixels in a column or a row
    struct Profiles
    {
        std::array<int32_t, COLUMNS> columns;
        std::array<int32_t, ROWS> rows;
    };

    // 64 * log2(green + 1): the camera brightening the whole picture then adds the same everywhere.
    static constexpr std::array<uint16_t, 32> LOG = {0,   64,  101, 128, 149, 165, 180, 192, 203, 213, 221,
                                                     229, 237, 244, 250, 256, 262, 267, 272, 277, 281, 285,
                                                     290, 293, 297, 301, 304, 308, 311, 314, 317, 320};

    static void measure(const uint16_t *pixels, Profiles &out)
    {
        out.columns.fill(0);
        out.rows.fill(0);
        for (int y = 0; y < ROWS * CELL; y += 2) // every second pixel of every second line
        {
            const uint16_t *p = pixels + y * COLUMNS * CELL;
            int32_t row = 0;
            for (int32_t &column : out.columns)
            {
                const int32_t two = LOG[p[0] >> 5 & 31] + LOG[p[2] >> 5 & 31];
                column += two;
                row += two;
                p += CELL;
            }
            out.rows[y / CELL] += row;
        }
        sharpen(out.columns, ROWS * 2);
        sharpen(out.rows, COLUMNS * 2);
    }

    // Each value less the mean around it: the slow change from the lens's dark corners stays in place while
    // the view moves, and would hold the search at no shift.
    template <size_t N> static void sharpen(std::array<int32_t, N> &values, int samples)
    {
        constexpr int AROUND = 7;
        const std::array<int32_t, N> raw = values;
        for (int i = 0; i < int(N); i++)
        {
            const int from = std::max(0, i - AROUND), to = std::min(int(N) - 1, i + AROUND);
            int32_t sum = 0;
            for (int k = from; k <= to; k++)
                sum += raw[size_t(k)];
            values[size_t(i)] = (raw[size_t(i)] - sum / (to - from + 1)) * 128 / samples;
        }
    }

    // Finds the shift of `now` against `before`, up to `reach` cells from `expected` (in UNITs).
    template <size_t N>
    static bool slide(const std::array<int32_t, N> &before, const std::array<int32_t, N> &now, int reach, int expected,
                      int &shift)
    {
        constexpr int CELL_UNITS = CELL * UNIT, FURTHEST = int(N) * 6 / 10;
        const int middle = (expected + (expected < 0 ? -CELL_UNITS / 2 : CELL_UNITS / 2)) / CELL_UNITS;
        const int first = std::max(middle - reach, -FURTHEST), last = std::min(middle + reach, FURTHEST);
        int32_t best = INT32_MAX;
        int at = first;
        for (int s = first; s <= last; s++)
            if (const int32_t d = difference(before, now, s); d < best)
                best = d, at = s;
        int32_t detail = 0;
        for (int i = 0; i < int(N); i++)
            detail += std::abs(before[size_t(i)]);
        detail = detail * 16 / int(N);
        if (detail < LEAST_DETAIL * 16 || best * 100 > detail * MOST_DIFFERENCE)
            return false;
        // Between cells: the lowest point of a curve through the best shift and its two neighbours.
        int part = 0;
        if (at > first && at < last)
        {
            const int32_t left = difference(before, now, at - 1), right = difference(before, now, at + 1);
            if (const int32_t bend = left - 2 * best + right; bend > 0)
                part = int((left - right) * (CELL_UNITS / 2) / bend);
        }
        shift = at * CELL_UNITS + part;
        return true;
    }

    // The mean difference where the two overlap, in 16ths.
    template <size_t N>
    static int32_t difference(const std::array<int32_t, N> &before, const std::array<int32_t, N> &now, int s)
    {
        const int count = int(N) - std::abs(s);
        const int32_t *a = before.data() + std::max(0, s), *b = now.data() + std::max(0, -s);
        int32_t sum = 0;
        for (int i = 0; i < count; i++)
            sum += std::abs(a[i] - b[i]);
        return sum * 16 / count;
    }

    // Chosen from a recording (hardware_probes/camera_turn): with something to follow, 95% of the profiles had
    // a detail over 900 and a difference under 71%; on a blank wall the detail was about 570.
    static constexpr int LEAST_DETAIL = 700;   // mean height of a profile's bumps
    static constexpr int MOST_DIFFERENCE = 90; // of the best shift, in percent of the detail

    Profiles before_ = {};
    Shift last_;
    bool started_ = false;
};
