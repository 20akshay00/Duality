// PathSearch<Graph>: A* ("A-star"), the cheapest path between two nodes of a graph, expanding
// the most promising node first by "cost so far + estimated cost left". It can stop after a
// budget of expansions and carry on next frame: step() run once or in many calls finds the
// same path (nothing in it depends on where a call ends).
//
// The graph is a template parameter, so the inner loop makes no virtual calls. It provides
//     int nodeCount() const;
//     void neighbours(int node, Visit visit) const;   // visit(next, stepCost), at most 8 times
//     int estimate(int node, int goal) const;          // never more than the true cost
// NavigationGrid (navigation_grid.h) is the first; waypoint graphs or navigation meshes would
// be others.
//
// The open list is a binary heap (the smallest priority on top; each push or pop moves an
// entry up or down at most log2(n) places) with decrease-key: each node knows its slot, so
// a node is in it at most once and the list never holds more than every node.

#pragma once

#include "duality/core/assert.h"
#include "duality/core/math/scalar/intrinsics.h" // DL_HOT
#include "duality/core/navigation/search_memory.h"

#include <cstdint>

enum class SearchStatus : uint8_t
{
    Running,
    Found,
    NoPath,
};

template <class Graph>
class PathSearch
{
public:
    PathSearch(const Graph &graph, SearchMemory &memory) : graph_(&graph), memory_(&memory) {}

    // Starts a search; both nodes must be valid. The previous search's results are gone.
    void begin(int start, int goal)
    {
        DL_ASSERT(graph_->nodeCount() <= memory_->capacity(),
                  "navigation: %d nodes, the search memory holds %d", graph_->nodeCount(), memory_->capacity());
        start_ = start, goal_ = goal, openCount_ = 0, expansions_ = 0;
        stamp_ = uint32_t(memory_->nextStamp()) << 24;
        status_ = SearchStatus::Running;
        SearchNode &s = memory_->nodes[start];
        s.costAndStamp = stamp_;
        s.from = uint16_t(start);
        s.heapSlot = SearchNode::NOT_OPEN;
        push(start, uint32_t(graph_->estimate(start, goal)));
    }

    // Expands at most `budget` nodes. DL_HOT (ITCM, ARM code): measured in melonDS on the chase
    // replay, a unit cost 9.0 us as Thumb from main RAM.
    DL_HOT SearchStatus step(int budget)
    {
        SearchNode *nodes = memory_->nodes;
        while (status_ == SearchStatus::Running && budget-- > 0)
        {
            if (openCount_ == 0)
            {
                status_ = SearchStatus::NoPath;
                break;
            }
            const int current = popTop();
            nodes[current].heapSlot = SearchNode::CLOSED;
            ++expansions_;
            if (current == goal_)
            {
                status_ = SearchStatus::Found;
                break;
            }
            const uint32_t base = nodes[current].costAndStamp & COST;
            // The graph only lists the neighbours here, so the work below is in the code once
            // rather than copied into each of the graph's neighbour cases (ITCM is 32 KB).
            int nexts[MAX_NEIGHBOURS], costs[MAX_NEIGHBOURS], count = 0;
            graph_->neighbours(current, [&](int next, int stepCost) DL_HOT_HELPER {
                DL_ASSERT(count < MAX_NEIGHBOURS, "navigation: more than %d neighbours", MAX_NEIGHBOURS);
                nexts[count] = next, costs[count++] = stepCost;
            });
            for (int i = 0; i < count; ++i)
            {
                const int next = nexts[i];
                SearchNode &n = nodes[next];
                const uint32_t cost = base + uint32_t(costs[i]);
                const bool seen = (n.costAndStamp & ~COST) == stamp_;
                if (seen && (n.heapSlot == SearchNode::CLOSED || cost >= (n.costAndStamp & COST)))
                    continue;
                DL_ASSERT(cost <= COST, "navigation: path cost %u past 24 bits", unsigned(cost));
                n.costAndStamp = stamp_ | cost;
                n.from = uint16_t(current);
                const uint32_t priority = cost + uint32_t(graph_->estimate(next, goal_));
                if (seen && n.heapSlot != SearchNode::NOT_OPEN)
                {
                    memory_->open[n.heapSlot].priority = priority;
                    siftUp(n.heapSlot);
                }
                else
                    push(next, priority);
            }
        }
        return status_;
    }

    SearchStatus status() const { return status_; }
    int start() const { return start_; }
    int goal() const { return goal_; }
    int expansions() const { return expansions_; }
    // After Found: the node a path node was reached from (the start's is itself).
    int from(int node) const { return memory_->nodes[node].from; }
    // After Found: the path's cost.
    int cost() const { return int(memory_->nodes[goal_].costAndStamp & COST); }

private:
    static constexpr uint32_t COST = 0x00FFFFFF;
    static constexpr int MAX_NEIGHBOURS = 8; // a data source lists at most this many

    // Ties go to the deeper node (higher cost so far): on open ground that runs straight
    // for the goal instead of widening, and keeps the order fixed whatever the budget.
    DL_HOT_HELPER bool before(const OpenEntry &a, const OpenEntry &b) const
    {
        if (a.priority != b.priority)
            return a.priority < b.priority;
        const uint32_t ca = memory_->nodes[a.node].costAndStamp & COST;
        const uint32_t cb = memory_->nodes[b.node].costAndStamp & COST;
        return ca != cb ? ca > cb : a.node < b.node;
    }

    DL_HOT_HELPER void place(int slot, const OpenEntry &e)
    {
        memory_->open[slot] = e;
        memory_->nodes[e.node].heapSlot = uint16_t(slot);
    }

    DL_HOT_HELPER void push(int node, uint32_t priority)
    {
        const int slot = openCount_++;
        place(slot, OpenEntry{priority, uint32_t(node)});
        siftUp(slot);
    }

    DL_HOT_HELPER void siftUp(int slot)
    {
        const OpenEntry e = memory_->open[slot];
        while (slot > 0)
        {
            const int parent = (slot - 1) / 2;
            if (!before(e, memory_->open[parent]))
                break;
            place(slot, memory_->open[parent]);
            slot = parent;
        }
        place(slot, e);
    }

    DL_HOT_HELPER int popTop()
    {
        OpenEntry *open = memory_->open;
        const int top = int(open[0].node);
        const OpenEntry last = open[--openCount_];
        int slot = 0;
        for (;;)
        {
            int child = 2 * slot + 1;
            if (child >= openCount_)
                break;
            if (child + 1 < openCount_ && before(open[child + 1], open[child]))
                ++child;
            if (!before(open[child], last))
                break;
            place(slot, open[child]);
            slot = child;
        }
        if (openCount_ > 0)
            place(slot, last);
        return top;
    }

    const Graph *graph_;
    SearchMemory *memory_;
    int start_ = 0, goal_ = 0, openCount_ = 0, expansions_ = 0;
    uint32_t stamp_ = 0;
    SearchStatus status_ = SearchStatus::NoPath;
};
