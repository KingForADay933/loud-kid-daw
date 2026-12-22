// LKA Campus track order: where a dragged track header lands in the playlist (Spec 9). AGPLv3.
//
// Headless, so the timeline tests check it. The track headers hand over their rows and the mouse;
// the answer goes to SongEditor::moveTracks. The mixer has no nesting, so it calls that directly.
#pragma once
#include <juce_core/juce_core.h>
#include <vector>

namespace campus::order
{
/** One header row, in display order. */
struct Row
{
    juce::String id;
    juce::String parentGroup;   // the group it is shown folded under, or empty
    bool isGroup = false;
    bool isBus = false;         // a bus row at the bottom (not a group)
    bool pinned = false;        // the mix bus and master: nothing moves them
    int y = 0, height = 0;
};

struct Drop
{
    bool valid = false;
    juce::String targetId;
    bool after = false;
    juce::String group;         // the group the tracks end up in, or empty
    int lineY = 0;              // where the drop line is drawn
};

/** Where `moving` would land if let go at y. Tracks land among tracks and buses among buses (buses
    always show at the bottom). Between a group's tracks, or on the lower half of its last one, is
    inside the group; a group itself only lands outside other groups. */
Drop planDrop (const std::vector<Row>& rows, const juce::StringArray& moving, int y);
} // namespace campus::order
