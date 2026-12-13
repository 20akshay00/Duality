// SearchMemory: the per-node scratch a PathSearch (path_search.h) works in, and its
// open list. Only one search runs at a time, so one SearchMemory serves the whole game:
// `shared()` is it, sized at scene load by the largest navigation region (`reserve`).
//
// 16 bytes a node: 8 of scratch (cost so far, the node it came from, its place in the open
// list, and a search stamp in the cost's top byte, so a new search needs no clearing) and 8
// for its place in the open list, which holds at most every node once. A 64x64 grid takes
// 64 KB. The open list never grows: it can't overflow, since a node is in it at most once.

#pragma once

#include <cstdint>

struct SearchNode
{
    uint32_t costAndStamp; // bits 0-23: cost so far; bits 24-31: the search that wrote it
    uint16_t from;         // the node it was reached from
    uint16_t heapSlot;     // its index in the open list, or one of the values below
    static constexpr uint16_t NOT_OPEN = 0xFFFF, CLOSED = 0xFFFE;
};

struct OpenEntry
{
    uint32_t priority; // cost so far + estimate; lower comes out first
    uint32_t node;
};

class SearchMemory
{
public:
    SearchMemory() = default;
    // Memory given by the caller (tests): `nodes` and `open` each hold `capacity` entries.
    SearchMemory(SearchNode *nodes, OpenEntry *open, int capacity);
    SearchMemory(const SearchMemory &) = delete;
    SearchMemory &operator=(const SearchMemory &) = delete;
    ~SearchMemory();

    // The game's one search memory.
    static SearchMemory &shared();

    // Room for searches over `nodeCount` nodes; grows (once per larger region, at scene load),
    // never shrinks. The only allocation navigation makes.
    void reserve(int nodeCount);
    int capacity() const { return capacity_; }

    // A new search's stamp; on wrap-around clears the stamps first.
    uint8_t nextStamp();

    // Who is searching in it now (a queue), so two regions' searches never interleave.
    const void *user = nullptr;

    SearchNode *nodes = nullptr;
    OpenEntry *open = nullptr;

private:
    int capacity_ = 0;
    uint8_t stamp_ = 0;
    bool owned_ = false;
};
