// What the camera saw when the ghost took its place, as a picture of 32x24 cells. When the player looks there
// again, a search finds how far the view is from the remembered one, which corrects what the summed shifts of
// turn_tracker.h lost on the way.
//
// The search tries every shift of up to 20 cells sideways and 12 up or down, which is too much for one frame:
// startLooking() keeps the picture to search in, and look() tries a few rows of shifts each frame.

#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>

class RememberedView
{
public:
    static constexpr int UNIT = 16; // dx() and dy() count in sixteenths of a screen pixel

    // Remembers this picture (256x192, 15-bit colours). False, with nothing remembered, when it has too little
    // detail to be known again.
    bool remember(const uint16_t *pixels)
    {
        looking_ = false;
        view_.take(pixels);
        saved_ = view_.squares[ROWS][COLUMNS] > LEAST_DETAIL * CELLS;
        return saved_;
    }
    void forget() { saved_ = looking_ = false; }
    bool saved() const { return saved_; }

    void startLooking(const uint16_t *pixels)
    {
        now_.take(pixels);
        nextDown_ = -REACH_DOWN;
        best_ = {};
        looking_ = saved_;
    }
    bool looking() const { return looking_; }

    // Tries `rows` more rows of shifts. True when that was the last of them: then found() has the answer.
    bool look(int rows)
    {
        for (; looking_ && rows > 0; rows--)
        {
            for (int across = -REACH_ACROSS; across <= REACH_ACROSS; across++)
                if (const int s = score(across, nextDown_); s > best_.score)
                    best_ = {across, nextDown_, s};
            if (++nextDown_ > REACH_DOWN)
            {
                looking_ = false;
                return true;
            }
        }
        return false;
    }

    // Whether the last search knew the view, and how far the camera's view is from it (right and down: positive).
    bool found() const { return best_.score >= KNOWN; }
    int dx() const { return between(best_.across, score(best_.across - 1, best_.down), score(best_.across + 1, best_.down)); }
    int dy() const { return between(best_.down, score(best_.across, best_.down - 1), score(best_.across, best_.down + 1)); }

private:
    static constexpr int COLUMNS = 32, ROWS = 24, CELLS = COLUMNS * ROWS, CELL = 8; // CELL: screen pixels a side
    static constexpr int REACH_ACROSS = 20, REACH_DOWN = 12;
    static constexpr int LEAST_OVERLAP = CELLS * 3 / 10; // cells both pictures must share
    static constexpr int FAINT = 82;        // added to a cell's square: noise alone must not look alike
    static constexpr int LEAST_DETAIL = 150; // mean square of a cell
    static constexpr int KNOWN = 256;       // score() from which it is the same view: a correlation of 0.5

    struct CellPicture
    {
        std::array<std::array<int16_t, COLUMNS>, ROWS> cells;            // 64 a doubling of the light, less the mean around
        std::array<std::array<int32_t, COLUMNS + 1>, ROWS + 1> squares; // sums of the squares above and left

        // 64 * log2(green + 1), as turn_tracker.h.
        static constexpr std::array<uint16_t, 32> LOG = {0,   64,  101, 128, 149, 165, 180, 192, 203, 213, 221,
                                                         229, 237, 244, 250, 256, 262, 267, 272, 277, 281, 285,
                                                         290, 293, 297, 301, 304, 308, 311, 314, 317, 320};

        void take(const uint16_t *pixels)
        {
            constexpr int AROUND = 3;
            // First the light of each cell, summed from the top left, for the means around.
            std::array<std::array<int32_t, COLUMNS + 1>, ROWS + 1> sums = {};
            for (int row = 0; row < ROWS; row++)
                for (int column = 0; column < COLUMNS; column++)
                {
                    int light = 0;
                    const uint16_t *p = pixels + (row * CELL * COLUMNS + column) * CELL;
                    for (int line = 0; line < CELL; line += 2, p += CELL * COLUMNS * 2)
                        light += LOG[p[line & 2 ? 2 : 0] >> 5 & 31] + LOG[p[line & 2 ? 6 : 4] >> 5 & 31];
                    cells[size_t(row)][size_t(column)] = int16_t(light);
                    sums[size_t(row + 1)][size_t(column + 1)] = light + sums[size_t(row)][size_t(column + 1)] +
                                                               sums[size_t(row + 1)][size_t(column)] -
                                                               sums[size_t(row)][size_t(column)];
                }
            squares = {};
            for (int row = 0; row < ROWS; row++)
                for (int column = 0; column < COLUMNS; column++)
                {
                    const int top = std::max(0, row - AROUND), bottom = std::min(ROWS, row + AROUND + 1);
                    const int left = std::max(0, column - AROUND), right = std::min(COLUMNS, column + AROUND + 1);
                    const int32_t mean = sumOf(sums, left, top, right, bottom) / ((bottom - top) * (right - left));
                    int16_t &cell = cells[size_t(row)][size_t(column)];
                    cell = int16_t((cell - mean) / 8);
                    squares[size_t(row + 1)][size_t(column + 1)] =
                        cell * cell + squares[size_t(row)][size_t(column + 1)] + squares[size_t(row + 1)][size_t(column)] -
                        squares[size_t(row)][size_t(column)];
                }
        }

        static int32_t sumOf(const std::array<std::array<int32_t, COLUMNS + 1>, ROWS + 1> &sums, int left, int top,
                             int right, int bottom)
        {
            return sums[size_t(bottom)][size_t(right)] - sums[size_t(top)][size_t(right)] -
                   sums[size_t(bottom)][size_t(left)] + sums[size_t(top)][size_t(left)];
        }
    };

    // How alike the pictures are with the view moved by so many cells: the square of their correlation, 1024
    // when equal; 0 when they are unlike or share too little.
    int score(int across, int down) const
    {
        const int width = COLUMNS - std::abs(across), height = ROWS - std::abs(down);
        if (width <= 0 || height <= 0 || width * height < LEAST_OVERLAP)
            return 0;
        const int viewLeft = std::max(0, across), viewTop = std::max(0, down);
        const int nowLeft = std::max(0, -across), nowTop = std::max(0, -down);
        int32_t both = 0;
        for (int y = 0; y < height; y++)
        {
            const int16_t *a = view_.cells[size_t(viewTop + y)].data() + viewLeft;
            const int16_t *b = now_.cells[size_t(nowTop + y)].data() + nowLeft;
            for (int x = 0; x < width; x++)
                both += a[x] * b[x];
        }
        if (both <= 0)
            return 0;
        const int32_t faint = FAINT * width * height;
        const int64_t a = faint + CellPicture::sumOf(view_.squares, viewLeft, viewTop, viewLeft + width, viewTop + height);
        const int64_t b = faint + CellPicture::sumOf(now_.squares, nowLeft, nowTop, nowLeft + width, nowTop + height);
        return int(int64_t(both) * both / (a * b / 1024 + 1));
    }

    // The top of a curve through the best score and its neighbours, in UNITs.
    int between(int cells, int less, int more) const
    {
        const int bend = 2 * best_.score - less - more;
        const int part = bend > 0 && less > 0 && more > 0 ? (more - less) * (CELL * UNIT / 2) / bend : 0;
        return cells * CELL * UNIT + part;
    }

    struct Best
    {
        int across = 0, down = 0, score = 0;
    };

    CellPicture view_ = {}, now_ = {};
    Best best_;
    int nextDown_ = 0;
    bool saved_ = false, looking_ = false;
};
