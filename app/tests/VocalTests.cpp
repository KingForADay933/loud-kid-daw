// LKA Campus take lanes, swipe comping, booth and record-range logic tests (Spec 8). AGPLv3.
// Run from CampusTimelineTests' main().
#include "Editor.h"
#include "NewSong.h"
#include "TimelineEdits.h"
#include "VocalLogic.h"
#include <cstdio>

using namespace campus;
using namespace campus::vocal;

namespace
{
int vfailures = 0, vchecks = 0;

void check (bool ok, const juce::String& what)
{
    ++vchecks;
    if (! ok)
    {
        ++vfailures;
        std::printf ("  [FAIL] %s\n", what.toRawUTF8());
    }
}

struct Rig
{
    std::unique_ptr<SongDocument> doc = createNewSong();
    SongEditor ed { *doc };
    juce::String vox;
    juce::StringArray takes;
    Rig()
    {
        vox = ed.addVocalBooth ("Vocal 1", "in1", false, false);
        // T1 covers 0-100000, T2 20000-60000, T3 40000-100000
        takes.add (ed.recordPass (vox, { "Audio/a.wav", "a", 1, 100000 }, { { 0, 0, 100000 } }, ed.allocatePass())[0]);
        takes.add (ed.recordPass (vox, { "Audio/b.wav", "b", 1, 100000 }, { { 20000, 20000, 40000 } }, ed.allocatePass())[0]);
        takes.add (ed.recordPass (vox, { "Audio/c.wav", "c", 1, 100000 }, { { 40000, 40000, 60000 } }, ed.allocatePass())[0]);
    }
    Track track() const { return doc->getSong().findTrack (vox); }
    Take take (int i) const { return Take (doc->getSong().findById (takes[i])); }
};

void testLanes()
{
    std::printf ("Take lanes: order, names, ratings filter (Spec 8)\n");
    Rig r;
    auto lanes = laneTakes (r.track(), RatingFilter::all);
    check (lanes.size() == 3 && lanes[0].getId() == r.takes[2] && lanes[2].getId() == r.takes[0], "newest take on top");
    check (takeName (r.track(), r.take (1)) == "T2", "default name T<number>");
    r.ed.renameTake (r.takes[1], "Hook fix");
    check (takeName (r.track(), r.take (1)) == "Hook fix", "own name wins");
    r.ed.swipeComp (r.vox, 0, 100000, r.takes[0]);   // comp = T1 only
    r.ed.rateTake (r.takes[1], 4);
    lanes = laneTakes (r.track(), RatingFilter::fourUp);
    check (lanes.size() == 2 && lanes[0].getId() == r.takes[1] && lanes[1].getId() == r.takes[0],
           "4 and up: the 4-star take, plus the take the comp plays");
    check (laneTakes (r.track(), RatingFilter::fiveOnly).size() == 1, "5 only: just the comp's take");
    check (r.track().getComp().size() == 1, "filtering never changes the comp");
    check (nextFilter (RatingFilter::fiveOnly) == RatingFilter::all && filterLabel (RatingFilter::threeUp) == "3 and up", "filter cycle and labels");
}

void testComping()
{
    std::printf ("Swipe comping: drag, click, Up/Down, boundaries (Spec 8)\n");
    Rig r;
    // After recording: T1 0-20000, T2 20000-40000, T3 40000-100000
    auto comp = r.track().getComp();
    check (comp.size() == 3 && comp[1].take == r.takes[1], "each pass won its range");

    auto sw = swipeRange (r.take (1), 70000, 10000);
    check (sw.start == 20000 && sw.end == 60000, "a swipe is kept inside the take's recorded range");
    check (swipeRange (r.take (1), 70000, 90000).isEmpty(), "a swipe that misses the take does nothing");

    auto click = clickRange (r.track(), r.take (0), 50000);
    check (click.start == 40000 && click.end == 100000, "click: the segment under it, edges kept");
    auto clickT2 = clickRange (r.track(), r.take (1), 50000);
    check (clickT2.start == 40000 && clickT2.end == 60000, "click: segment cut to the take's own range");
    check (clickRange (r.track(), r.take (1), 70000).isEmpty(), "click where the take was not recorded: nothing");

    r.ed.swipeComp (r.vox, 30000, 20000, {});        // silence 30000-50000
    auto gap = clickRange (r.track(), r.take (0), 35000);
    check (gap.start == 30000 && gap.end == 50000, "click on silence fills the gap");

    r.ed.swipeComp (r.vox, 0, 100000, r.takes[0]);   // comp = T1 everywhere
    r.ed.swipeComp (r.vox, 40000, 20000, r.takes[0]);
    comp = r.track().getComp();
    check (neighbourTake (r.track(), 0, -1, RatingFilter::all).isEmpty(), "Up from T1 over the whole song: no other take covers it");
    r.ed.swipeComp (r.vox, 40000, 20000, r.takes[1]); // T1 | T2 40000-60000 | T1
    comp = r.track().getComp();
    check (comp.size() == 3, "three segments");
    check (neighbourTake (r.track(), 1, -1, RatingFilter::all) == r.takes[2], "Up from T2: T3 (lane above) covers 40000-60000");
    check (neighbourTake (r.track(), 1, +1, RatingFilter::all) == r.takes[0], "Down from T2: T1");
    check (neighbourTake (r.track(), 0, -1, RatingFilter::all).isEmpty(), "Up from T1 at 0-40000: no take above covers it");

    check (boundaryNear (comp, 40100, 200) == 1 && boundaryNear (comp, 50000, 200) == -1, "boundary under the mouse");
    check (boundaryFade (comp[1], 48000) == 480, "default comp crossfade 10 ms");
    r.ed.setCompFade (r.vox, 1, 9600);
    check (boundaryFade (r.track().getComp()[1], 48000) == 9600, "own crossfade length");
}

void testBoothAndRecord()
{
    std::printf ("Vocal booth and record ranges (Specs 4, 8)\n");
    juce::StringArray labels;
    auto ids = inputChoices ({ "Mic/Line 1", "Inst 2" }, &labels);
    check ((ids == juce::StringArray { "in1", "in2", "in1+2" }), "2i2: In 1, In 2, In 1+2");
    check (labels[0] == "In 1 (Mic/Line 1), mono" && labels[2] == "In 1+2, stereo", "input labels");
    check (inputChoices ({}).size() == 1, "no device: In 1");

    auto doc = createNewSong();
    SongEditor ed (*doc);
    auto song = doc->getSong();
    check (nextVocalName (song) == "Vocal 1", "first booth: Vocal 1");
    check (! existingBooth (song).isValid(), "no booth yet");
    check (trackToArm (song, {}).isEmpty(), "nothing to arm: open Add vocal booth");
    const auto v1 = ed.addVocalBooth ("Vocal 1", "in1", false, false);
    check (nextVocalName (song) == "Vocal 2" && existingBooth (song).getId() == v1, "second booth: Vocal 2 on the same booth");
    check (anyArmed (song), "booth arms its track");
    ed.setArmed (v1, false);
    const auto gtr = ed.addTrack (TrackType::audio, "Gtr");
    check (trackToArm (song, gtr) == gtr, "R1: the selected audio track");
    check (trackToArm (song, song.getTracks().front().getId()) == v1, "R1: an instrument is selected: the first vocal");

    check (! recordRange (song, {}).has_value(), "no punch, no selection: record from the playhead");
    auto sel = recordRange (song, { 3840, 7680 });
    check (sel.has_value() && sel->start == 3840, "selection record");
    ed.setPunch (7680, 11520, true);
    auto pr = recordRange (song, { 3840, 7680 });
    check (pr.has_value() && pr->start == 7680 && pr->end == 11520, "punch markers win over the selection");
    ed.setPunch (7680, 11520, false);
    check (recordRange (song, { 3840, 7680 })->start == 3840, "punch off: the selection again");

    RollSettings roll;
    check (roll.pre() == 2.0 && roll.post() == 1.0, "2 bars pre-roll, 1 bar post-roll");
    roll.enabled = false;
    check (roll.pre() == 0.0 && roll.post() == 0.0, "Ctrl+K off: none");
    roll.enabled = true;
    const auto songMap = song.getTempoMap();
    auto plan = rollPlan (std::nullopt, 3840 * 4, roll, 3840);
    check (plan.start == 3840 * 2 && plan.in == 3840 * 4 && plan.stop < 0 && ! plan.hasPostroll(), "from the playhead: 2 bars of pre-roll, no end");
    check (describeRoll (plan, songMap) == "2 bars of pre-roll, recording from 5.1.1.", describeRoll (plan, songMap).toRawUTF8());
    plan = rollPlan (Range { 3840, 7680 }, 0, roll, 3840);
    check (plan.start == 0 && plan.countIn == 3840 && plan.stop == 7680 + 3840, "a range at bar 2: a bar of clicks, a bar of song, a bar of post-roll");
    check (describeRoll (plan, songMap) == "1 bar of clicks, 1 bar of pre-roll, recording from 2.1.1 to 3.1.1, then 1 bar of post-roll.", describeRoll (plan, songMap).toRawUTF8());
    check (plan.loopWouldCut (7680) && plan.loopWouldCut (7680 + 3840) && ! plan.loopWouldCut (7680 * 2), "loops that end inside the pass would cut it");
    roll.enabled = false;
    plan = rollPlan (std::nullopt, 0, roll, 3840);
    check (plan.countIn == 0 && ! plan.hasPreroll() && describeRoll (plan, songMap).isEmpty(), "roll off: starts at once");
    check (estimatedRoundTripMs (128, 48000.0) > 7.0 && estimatedRoundTripMs (512, 48000.0) > latencyWarningMs, "latency estimate");
}
} // namespace

void testTakeClips()
{
    std::printf ("Take lanes hold clips: split, move between takes, trim, delete, insert time (format 3)\n");
    Rig r;
    TimelineEditor edits (*r.doc);
    const auto map = r.doc->getSong().getTempoMap();
    auto clipsOf = [&] (int i) { return r.take (i).getClips(); };
    // Comp after recording: T1 0-20000, T2 20000-40000, T3 40000-100000
    const auto t3clip = clipsOf (2)[0].getId();
    const auto splitTick = map.samplesToTicks (70000);
    auto right = edits.splitClipsAt ({ t3clip }, splitTick);
    check (right.size() == 1 && clipsOf (2).size() == 2, "Ctrl+E splits a take's clip into two clips on its lane");
    auto comp = r.track().getComp();
    check (comp.size() == 3 && comp[2].take == r.takes[2] && comp[2].end() == 100000, "both halves still play: the comp is unchanged");

    // Drag the right half onto T1's lane, a bit later: it is still heard, from T1's lane.
    const auto toTick = map.samplesToTicks (map.ticksToSamples (splitTick) + 4800);
    check (edits.moveClips ({ { right[0], toTick, r.takes[0] } }).wasOk(), "move a split half to another take lane");
    check (clipsOf (2).size() == 1 && clipsOf (0).size() == 2, "it now sits on T1's lane");
    comp = r.track().getComp();
    const int at = Comp::segmentAt (comp, 80000);
    check (at >= 0 && comp[(size_t) at].take == r.takes[0], "the comp plays it from T1's lane at its new place");
    const auto moved = Clip (r.doc->getSong().findById (right[0]));
    check (moved.getStart() > 70000 && moved.getLock() == LockMode::time, "moved later, still time-locked");
    check (clipsOf (0).size() == 2 && clipsOf (0)[0].getStart() < clipsOf (0)[1].getStart(), "clips on a take lane stay in time order");

    // Undo puts it back in one step.
    r.doc->undoLast();
    check (clipsOf (2).size() == 2 && r.track().getComp().size() == 3, "one undo for the move and its comp change");

    // Clicking a take lane in a gap between its clips does nothing there.
    edits.trimEnd (clipsOf (2)[0].getId(), map.samplesToTicks (60000));
    check (clickRange (r.track(), r.take (2), 65000).isEmpty(), "a click in a gap between a take's clips does nothing");

    // Delete a range on the vocal track: the take clips in it go and the comp is silent there.
    const auto a = map.samplesToTicks (10000), b = map.samplesToTicks (30000);
    edits.deleteRange ({ a, b, { r.vox } });
    comp = r.track().getComp();
    const int mid = Comp::segmentAt (comp, 20000);
    check (mid < 0 || comp[(size_t) mid].take.isEmpty(), "deleting a range silences the comp there");
    check (! r.take (1).covers (map.ticksToSamples (a) + 10, map.ticksToSamples (b) - 10), "...and removes the take audio there");

    // Insert time pushes the take clips and the comp together.
    const auto before = r.track().getComp();
    const auto bar = map.ticksPerBar();
    edits.insertTime (0, bar);
    const auto shift = map.ticksToSamples (bar);
    const auto after = r.track().getComp();
    check (! after.empty() && after.front().start == before.front().start + shift, "insert time moves the comp");
    check (clipsOf (0)[0].getStart() == shift, "...and the take clips");
    edits.deleteTime (0, bar);
    check (r.track().getComp() == before, "delete time puts the comp back");

    // Paste onto the vocal track: one new take lane that plays.
    const auto n = r.track().getTakes().size();
    auto cb = edits.copyToClipboard ({ clipsOf (0)[0].getId() });
    auto pasted = edits.paste (cb, r.vox, map.samplesToTicks (500000));
    check (pasted.size() == 1 && r.track().getTakes().size() == n + 1, "paste on a vocal track makes a take lane");
    comp = r.track().getComp();
    const int p = Comp::segmentAt (comp, map.ticksToSamples (map.samplesToTicks (500000)) + 100);
    check (p >= 0 && comp[(size_t) p].take == r.track().getTakes().back().getId(), "...and the pasted clip plays");
}

int runVocalTests (int& checks, int& failures)
{
    testLanes();
    testComping();
    testTakeClips();
    testBoothAndRecord();
    checks += vchecks;
    failures += vfailures;
    return vfailures;
}
