// LKA Campus track order tests: where a dragged track header lands (Spec 9). AGPLv3.
#include "TrackOrder.h"
#include <cstdio>

using namespace campus::order;

void runTrackOrderTests (int& checks, int& failures)
{
    std::printf ("Dragging track headers\n");
    auto expect = [&] (bool ok, const char* what)
    {
        ++checks;
        if (! ok) { ++failures; std::printf ("  [FAIL] %s\n", what); }
    };
    // A 0-70, G 70-100 (B 100-170, C 170-240), D 240-310, then buses X, Y, mix, master.
    const std::vector<Row> rows {
        { "A", "", false, false, false, 0, 70 }, { "G", "", true, false, false, 70, 30 },
        { "B", "G", false, false, false, 100, 70 }, { "C", "G", false, false, false, 170, 70 },
        { "D", "", false, false, false, 240, 70 },
        { "X", "", false, true, false, 310, 30 }, { "Y", "", false, true, false, 340, 30 },
        { "Mix", "", false, true, true, 370, 30 }, { "Master", "", false, true, true, 400, 30 } };
    auto lands = [&] (const char* id, int y, const char* target, bool after, const char* group, int line)
    {
        const auto d = planDrop (rows, { id }, y);
        return d.valid && d.targetId == target && d.after == after && d.group == group && d.lineY == line;
    };
    expect (lands ("D", 10, "A", false, "", 0), "top half of a track: before it");
    expect (lands ("D", -50, "A", false, "", 0), "above everything: first");
    expect (lands ("D", 60, "G", false, "", 70), "bottom half: before the next row");
    expect (lands ("D", 95, "B", false, "G", 100), "under a group's header: first in the group");
    expect (lands ("D", 160, "B", true, "G", 170), "between a group's tracks: in the group");
    expect (lands ("A", 230, "C", true, "G", 240), "lower half of the group's last track: last in the group");
    expect (lands ("A", 250, "D", false, "", 240), "upper half of the track below: outside the group");
    expect (lands ("A", 300, "D", true, "", 310), "last track");
    expect (lands ("A", 390, "D", true, "", 310), "over the buses: still last among the tracks");
    expect (lands ("G", 305, "D", true, "", 310), "a group moves to the end");

    auto two = rows;
    two.push_back ({ "H", "", true, false, false, 500, 30 });
    auto d = planDrop (two, { "H" }, 120);
    expect (d.valid && d.targetId == "G" && ! d.after && d.group.isEmpty() && d.lineY == 70, "a group dropped in a group's top half lands above it");
    d = planDrop (two, { "H" }, 200);
    expect (d.valid && d.targetId == "D" && ! d.after && d.group.isEmpty() && d.lineY == 240, "in its bottom half: below it");

    expect (lands ("Y", 315, "X", false, "", 310), "buses reorder among buses");
    expect (lands ("X", 420, "Y", true, "", 370), "a bus never goes past the mix bus");
    expect (lands ("X", 20, "X", false, "", 310), "or up among the tracks");
    expect (! planDrop (rows, { "Mix" }, 20).valid && ! planDrop (rows, { "Master" }, 20).valid, "the mix bus and master don't move");
    expect (! planDrop (rows, { "gone" }, 20).valid && ! planDrop (rows, {}, 20).valid, "nothing to move");

    // The group's tracks are the last rows.
    const std::vector<Row> tail { { "A", "", false, false, false, 0, 70 }, { "G", "", true, false, false, 70, 30 }, { "B", "G", false, false, false, 100, 70 } };
    d = planDrop (tail, { "A" }, 150);
    expect (d.targetId == "B" && d.after && d.group == "G", "last row in a group: its lower half is inside");
    d = planDrop (tail, { "A" }, 200);
    expect (d.targetId == "G" && d.after && d.group.isEmpty(), "below it is outside, after the whole group");
}
