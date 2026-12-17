#include "duality/nodes/object/group_memberships.h"

#include "duality/core/assert.h"
#include "duality/nodes/object/node.h"

namespace {

int find(const GroupMembership *pairs, int count, const Node &node, uint32_t group)
{
    for (int i = 0; i < count; i++)
        if (pairs[i].node == &node && pairs[i].group == group)
            return i;
    return -1;
}

} // namespace

void GroupMemberships::add(Node &node, uint32_t group)
{
    if (find(pairs_, count_, node, group) >= 0)
        return;
    if (count_ == CAPACITY)
        DL_PANIC("addToGroup: node '%s': all %d group memberships are used "
                 "(Project Settings > Engine limits > Group memberships)",
                 node.name(), CAPACITY);
    DL_ASSERT(node.groupCount_ < 255, "addToGroup: node '%s' is in 255 groups already", node.name());
    pairs_[count_++] = {group, &node};
    node.groupCount_++;
}

void GroupMemberships::remove(Node &node, uint32_t group)
{
    int i = find(pairs_, count_, node, group);
    if (i < 0)
        return;
    for (count_--; i < count_; i++) // shift down: queries keep the order pairs were added in
        pairs_[i] = pairs_[i + 1];
    node.groupCount_--;
}

bool GroupMemberships::contains(const Node &node, uint32_t group)
{
    return node.groupCount_ && find(pairs_, count_, node, group) >= 0;
}

void GroupMemberships::removeAll(Node &node)
{
    int kept = 0;
    for (int i = 0; i < count_; i++)
        if (pairs_[i].node != &node)
            pairs_[kept++] = pairs_[i];
    count_ = kept;
    node.groupCount_ = 0;
}
