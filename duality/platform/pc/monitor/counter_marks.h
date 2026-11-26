// CounterMarks: the highest value each counter (resource_snapshot.h) has reached
// since the scene started: what decides whether a scene fits on the DS, since a
// burst of sprites for a few frames needs the room as much as a steady load does.
// PC only.

#pragma once

#include "duality/platform/pc/monitor/resource_snapshot.h"

#include <algorithm>

class CounterMarks
{
public:
    void record(const ResourceSnapshot &snapshot)
    {
        for (int i = 0; i < COUNTER_COUNT; i++)
            highest_[i] = std::max(highest_[i], snapshot.counters[i]);
    }
    void reset() { std::fill(std::begin(highest_), std::end(highest_), 0); }
    int highest(Counter counter) const { return highest_[int(counter)]; }

private:
    int highest_[COUNTER_COUNT] = {};
};
