#include "duality/core/navigation/search_memory.h"

#include "duality/core/assert.h"

#include <cstring>

SearchMemory::SearchMemory(SearchNode *nodes, OpenEntry *open, int capacity)
    : nodes(nodes), open(open), capacity_(capacity)
{
    std::memset(nodes, 0, sizeof(SearchNode) * size_t(capacity));
}

SearchMemory::~SearchMemory()
{
    if (owned_)
    {
        delete[] nodes;
        delete[] open;
    }
}

SearchMemory &SearchMemory::shared()
{
    static SearchMemory memory;
    return memory;
}

void SearchMemory::reserve(int nodeCount)
{
    if (nodeCount <= capacity_)
        return;
    DL_ASSERT(!user, "navigation: a region with more cells entered while a search was running");
    DL_ASSERT(nodeCount <= 65534, "navigation: %d cells, at most 65534 in one region", nodeCount);
    if (owned_)
    {
        delete[] nodes;
        delete[] open;
    }
    nodes = new SearchNode[size_t(nodeCount)]();
    open = new OpenEntry[size_t(nodeCount)];
    capacity_ = nodeCount;
    owned_ = true;
    stamp_ = 0;
}

uint8_t SearchMemory::nextStamp()
{
    if (++stamp_ == 0)
    {
        std::memset(nodes, 0, sizeof(SearchNode) * size_t(capacity_));
        stamp_ = 1;
    }
    return stamp_;
}
