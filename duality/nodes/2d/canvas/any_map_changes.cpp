#include "duality/nodes/2d/canvas/any_map_changes.h"

#include <algorithm>
#include <cstring>

void AnyMapChanges::copyFrom(const AnyMapChanges &other)
{
    header_ = other.header_;
    header_.count = std::min(header_.count, uint32_t(capacity_));
    if (this != &other)
        std::memcpy(cells_, other.cells_, header_.count * sizeof(Cell));
}

void AnyMapChanges::write(uint8_t *out) const
{
    std::memset(out, 0, sizeof(Header) + size_t(capacity_) * sizeof(Cell));
    std::memcpy(out, &header_, sizeof(Header));
    std::memcpy(out + sizeof(Header), cells_, header_.count * sizeof(Cell));
}

// A record of another capacity, or a damaged one, gives the cells that are there and fit. Whether they suit
// the map is checked when they are restored.
void AnyMapChanges::read(const uint8_t *in, int size)
{
    header_ = {};
    if (size < int(sizeof(Header)))
        return;
    std::memcpy(&header_, in, sizeof(Header));
    const uint32_t there = uint32_t(size - int(sizeof(Header))) / uint32_t(sizeof(Cell));
    header_.count = std::min({header_.count, there, uint32_t(capacity_)});
    std::memcpy(cells_, in + sizeof(Header), header_.count * sizeof(Cell));
}
