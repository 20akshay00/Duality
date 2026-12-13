#include "duality/core/navigation/navigation_bake.h"

namespace {
NavigationBakeEntry *bakeList = nullptr;
}

NavigationBakeEntry::NavigationBakeEntry(const NavigationBake &bake) : bake_(&bake), next_(bakeList) { bakeList = this; }

NavigationBakeEntry::~NavigationBakeEntry()
{
    for (NavigationBakeEntry **link = &bakeList; *link; link = &(*link)->next_)
        if (*link == this)
        {
            *link = next_;
            break;
        }
}

const NavigationBake *NavigationBake::find(uint32_t id)
{
    for (const NavigationBakeEntry *e = bakeList; e; e = e->next())
        if (e->bake().id == id)
            return &e->bake();
    return nullptr;
}
