// LKA Campus track order. AGPLv3.
#include "TrackOrder.h"

namespace campus::order
{
Drop planDrop (const std::vector<Row>& rows, const juce::StringArray& moving, int y)
{
    bool movingGroup = false, movingBus = false, any = false;
    for (auto& r : rows)
        if (moving.contains (r.id))
        {
            if (r.pinned) return {};
            any = true;
            movingGroup = movingGroup || r.isGroup;
            movingBus = movingBus || r.isBus;
        }
    if (! any) return {};

    std::vector<Row> places;
    for (auto& r : rows)
    {
        if (r.isBus != movingBus || r.pinned) continue;
        // A moving group sees another group and its tracks as one block.
        if (movingGroup && r.parentGroup.isNotEmpty() && ! places.empty())
            places.back().height = r.y + r.height - places.back().y;
        else
            places.push_back (r);
    }
    if (places.empty()) return {};

    size_t i = 0;
    while (i + 1 < places.size() && y >= places[i].y + places[i].height) ++i;
    const auto& r = places[i];
    const auto* next = i + 1 < places.size() ? &places[i + 1] : nullptr;

    Drop d;
    d.valid = true;
    if (y < r.y + r.height / 2)
    {
        d.targetId = r.id;
        d.group = r.parentGroup;
        d.lineY = r.y;
        return d;
    }
    d.lineY = r.y + r.height;
    const bool pastTheEnd = y >= r.y + r.height;   // below the last track: outside any group
    if (r.parentGroup.isNotEmpty() && ! pastTheEnd)
    {
        d.targetId = r.id;
        d.after = true;
        d.group = r.parentGroup;
    }
    else if (next != nullptr)
    {
        // Before the next row, so a split kit's channels stay beside their kit.
        d.targetId = next->id;
        d.group = next->parentGroup;
    }
    else
    {
        d.targetId = r.parentGroup.isNotEmpty() ? r.parentGroup : r.id;
        d.after = true;
    }
    return d;
}
} // namespace campus::order
