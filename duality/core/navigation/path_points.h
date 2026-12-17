// PathPoints and StringPull: a found path's cells turned into a few corner points ("string
// pulling": as if a string laid along the cells were pulled tight around the corners).
//
// StringPull walks the path back from the goal (that's how a search leaves it: each node
// knows where it came from). From each kept point it looks further along while a straight line
// to the next cell crosses only open cells (Graph::lineOpen); where it can't, the last cell it
// could see becomes a corner. It can stop after a budget of work and carry on next frame.
//
// At most MAX_PATH_POINTS are kept: the ones nearest the start. A longer path is `truncated`:
// its last point is not the goal, and the agent searches again on reaching it.

#pragma once

#include "duality/core/memory/engine_limits.h"
#include "duality/core/navigation/path_search.h"

#include <cstdint>

struct PathPoints
{
    static constexpr int MAX_PATH_POINTS = DL_PATH_POINTS; // core/memory/engine_limits.h
    // Nodes from the first step after the start to the goal (or the last kept point).
    uint16_t nodes[MAX_PATH_POINTS];
    int count = 0;
    bool truncated = false;
};

template <class Graph>
class StringPull
{
public:
    // Starts on a search that has just returned Found. Overwrites `out`.
    void begin(const Graph &graph, const PathSearch<Graph> &search, PathPoints &out)
    {
        graph_ = &graph, search_ = &search, out_ = &out;
        reversed_ = 0, dropped_ = false;
        anchor_ = search.goal();
        last_ = search.from(anchor_);
        done_ = anchor_ == search.start();
        keep(anchor_);
        if (done_)
            finish();
    }

    // Spends about `budget` units of work (cells looked at); true when finished. `spent`
    // grows by the work done.
    bool step(int budget, int &spent)
    {
        while (!done_ && budget > 0)
        {
            if (last_ == search_->start())
            {
                done_ = true;
                finish();
                break;
            }
            const int next = search_->from(last_);
            int cells = 0;
            if (!graph_->lineOpen(anchor_, next, cells))
            {
                keep(last_);
                anchor_ = last_;
            }
            last_ = next;
            budget -= cells + 1;
            spent += cells + 1;
        }
        return done_;
    }

    bool done() const { return done_; }

private:
    // Points arrive goal first; a ring keeps the latest MAX_PATH_POINTS (nearest the start).
    void keep(int node)
    {
        ring_[reversed_ % PathPoints::MAX_PATH_POINTS] = uint16_t(node);
        if (++reversed_ > PathPoints::MAX_PATH_POINTS)
            dropped_ = true;
    }

    void finish()
    {
        const int n = reversed_ < PathPoints::MAX_PATH_POINTS ? reversed_ : PathPoints::MAX_PATH_POINTS;
        for (int i = 0; i < n; ++i) // newest (nearest the start) first
            out_->nodes[i] = ring_[(reversed_ - 1 - i) % PathPoints::MAX_PATH_POINTS];
        out_->count = n;
        out_->truncated = dropped_;
    }

    const Graph *graph_ = nullptr;
    const PathSearch<Graph> *search_ = nullptr;
    PathPoints *out_ = nullptr;
    uint16_t ring_[PathPoints::MAX_PATH_POINTS];
    int reversed_ = 0, anchor_ = 0, last_ = 0;
    bool done_ = true, dropped_ = false;
};
