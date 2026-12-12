// LKA Campus take lanes, swipe comping, booth and record-range logic tests (Spec 8). AGPLv3.
// Run from CampusTimelineTests' main().
#include "Editor.h"
#include "NewSong.h"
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
    check (estimatedRoundTripMs (128, 48000.0) > 7.0 && estimatedRoundTripMs (512, 48000.0) > latencyWarningMs, "latency estimate");
}
} // namespace

int runVocalTests (int& checks, int& failures)
{
    testLanes();
    testComping();
    testBoothAndRecord();
    checks += vchecks;
    failures += vfailures;
    return vfailures;
}
