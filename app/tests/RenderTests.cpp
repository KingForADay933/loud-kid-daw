// LKA Campus render in place tests (Spec 21): what each request renders and where the result
// goes, the song the render engine plays, applying a render as one undo step, Unrender, and
// Consolidate. Headless: the files here are pool entries only (the render itself is tested in
// CampusPluginTests). AGPLv3.
#include "NewSong.h"
#include "RenderLogic.h"
#include "SongFolder.h"
#include "TimelineEdits.h"
#include <cstdio>

using namespace campus;
using namespace campus::render;

namespace
{
int* gChecks = nullptr;
int* gFailures = nullptr;

void expect (bool ok, const juce::String& what)
{
    ++*gChecks;
    if (! ok)
    {
        ++*gFailures;
        std::printf ("  [FAIL] %s\n", what.toRawUTF8());
    }
}

constexpr juce::int64 BAR = ticksPerQuarter * 4;

struct Rig
{
    std::unique_ptr<SongDocument> doc = createNewSong ({ "Render", 48000, true, true, false });
    SongEditor ed { *doc };
    TempoMap map() const { return doc->getSong().getTempoMap(); }
    Song song() const { return doc->getSong(); }

    juce::String kit, beat, verb;
    Rig()
    {
        ed.setPlayMode (PlayMode::song);
        kit = song().getTracks().front().getId();
        beat = song().getPatterns().front().getId();
        ed.setPatternBars (beat, 1);   // these tests count in one-bar loops
        verb = ed.addTrack (TrackType::bus, "Verb", BusKind::fx);   // every strip gets a send to it
        doc->getUndoManager().clearUndoHistory();
    }
    juce::String laneOf (const juce::String& trackId) { return song().findTrack (trackId).getLanes().front().getId(); }
    juce::String audio (const juce::String& name, juce::int64 length, int channels = 1)
    {
        return ed.addAudioFile ({ "Audio/" + name + ".wav", "h-" + name, channels, length });
    }
    Rendered rendered (const juce::String& name, juce::int64 length, int channels = 1)
    {
        Rendered r;
        r.file = { "Audio/" + name + ".wav", "h-" + name, channels, length };
        return r;
    }
    Plan only (const Request& r, Scope scope)
    {
        std::vector<Plan> p;
        auto res = plan (song(), r, scope, p);
        expect (res.wasOk() && p.size() == 1, "one plan: " + res.getErrorMessage());
        return p.empty() ? Plan() : p.front();
    }
    int trackIndex (const juce::String& id)
    {
        auto ts = song().getTracks();
        for (int i = 0; i < (int) ts.size(); ++i) if (ts[(size_t) i].getId() == id) return i;
        return -1;
    }
};

void testPlans()
{
    std::printf ("Render in place: what each pick renders (Spec 21 tables)\n");
    Rig rig;
    const auto c1 = rig.ed.addPatternClip (rig.laneOf (rig.kit), rig.beat, 0);
    const auto c2 = rig.ed.addPatternClip (rig.laneOf (rig.kit), rig.beat, BAR * 2);
    Request pr;
    pr.trackId = rig.kit;
    pr.clipIds = { c2, c1 };
    expect (defaultScope (rig.song(), pr) == Scope::withInserts, "Q54: pattern clips default to With inserts");
    auto p = rig.only (pr, Scope::withInserts);
    expect (p.outcome == Outcome::newTrack && p.pieces.size() == 2 && p.tail, "Q55: pattern clips go to a new track, one piece per clip, with the tail");
    expect (p.start == 0 && p.end == rig.map().ticksToSamples (BAR * 3), "it renders from the first clip to the end of the last");
    expect (p.pieces[0].lock == LockMode::beat && p.pieces[1].startTick == BAR * 2, "pattern renders are beat-locked, at the clips' ticks");
    expect (p.describe == "2 pattern clips on Kit", "described for the menu (" + p.describe + ")");

    // Audio track
    const auto audioTrack = rig.ed.addTrack (TrackType::audio, "Gtr");
    const auto a = rig.audio ("gtr", 96000);
    const auto ac1 = rig.ed.addAudioClip (rig.laneOf (audioTrack), a, 0, LockMode::time);
    const auto ac2 = rig.ed.addAudioClip (rig.laneOf (audioTrack), a, 120000, LockMode::time);
    rig.ed.setInsert (ac1, 0, InsertType::vstrip);   // clip FX on the first clip only
    Request ar;
    ar.trackId = audioTrack;
    ar.clipIds = { ac1, ac2 };
    expect (defaultScope (rig.song(), ar) == Scope::clipOnly, "Q54: audio clips default to Clip only");
    std::vector<Plan> plans;
    expect (plan (rig.song(), ar, Scope::clipOnly, plans).wasOk() && plans.size() == 2, "Clip only on two audio clips: two renders, each replaces its clip");
    if (plans.size() == 2)
    {
        expect (plans[0].outcome == Outcome::replaceClip && plans[0].clipId == ac1 && plans[0].tail && plans[0].maxEnd == 120000,
                "a clip with clip FX keeps its tail, up to the next clip on the lane");
        expect (! plans[1].tail, "a clip without clip FX has no tail");
    }
    auto withIns = rig.only (ar, Scope::withInserts);
    expect (withIns.outcome == Outcome::newTrack && withIns.pieces[0].lock == LockMode::time, "With inserts on audio clips: a new track; audio keeps its lock mode");

    Request whole;
    whole.trackId = rig.kit;
    auto w = rig.only (whole, Scope::withInserts);
    expect (w.wholeTrack && w.outcome == Outcome::newTrack && w.pieces.size() == 1, "a track header: the whole track to a new track");

    Request range;
    range.trackId = rig.kit;
    range.startTick = BAR / 2;
    range.endTick = BAR * 2 + BAR / 2;
    auto rp = rig.only (range, Scope::withInserts);
    expect (rp.cutToRange && ! rp.wholeTrack && rp.start == rig.map().ticksToSamples (BAR / 2), "a range renders the range, cut there");

    // Vocal
    const auto vox = rig.ed.addTrack (TrackType::vocal, "Hook");
    const auto pass = rig.ed.allocatePass();
    rig.ed.recordPass (vox, { "Audio/Hook P1 T1.wav", "h1", 1, 480000 }, { { 48000, 0, 480000 } }, pass);
    Request vr;
    vr.trackId = vox;
    expect (defaultScope (rig.song(), vr) == Scope::clipOnly, "vocals default to Clip only");
    auto v = rig.only (vr, Scope::clipOnly);
    expect (v.outcome == Outcome::newTake && v.start == 48000 && v.end == 528000 && ! v.tail, "Q56: a vocal comp renders to a new take, over the comp, no tail");
    auto vi = rig.only (vr, Scope::withInserts);
    expect (vi.outcome == Outcome::newTrack && vi.wholeTrack, "a vocal With inserts: a new track");

    Request bad;
    bad.trackId = rig.kit;
    bad.clipIds = { c1 };
    bad.consolidate = true;
    expect (plan (rig.song(), bad, Scope::clipOnly, plans).failed() && ! canConsolidate (rig.song(), bad), "Consolidate refuses pattern clips");
    Request empty;
    empty.trackId = rig.ed.addTrack (TrackType::audio, "Empty");
    expect (plan (rig.song(), empty, Scope::clipOnly, plans).failed() && ! canRender (rig.song(), empty), "an empty track has nothing to render");
    Request master;
    master.trackId = rig.song().getMaster().getId();
    expect (plan (rig.song(), master, Scope::withInserts, plans).failed(), "buses and the master are not rendered in place");
}

void testRenderSong()
{
    std::printf ("Render in place: the song the render engine plays\n");
    Rig rig;
    const auto c1 = rig.ed.addPatternClip (rig.laneOf (rig.kit), rig.beat, 0);
    const auto c2 = rig.ed.addPatternClip (rig.laneOf (rig.kit), rig.beat, BAR * 2);
    rig.ed.setFader (rig.kit, -6.0);
    rig.ed.setPan (rig.kit, 0.5);
    rig.ed.setInsert (rig.kit, 0, InsertType::vstrip);
    rig.ed.addAutoLane (rig.kit, autom::ParamId::fader, {}, { { 0, -3.0 } });
    const auto other = rig.ed.addTrack (TrackType::audio, "Other");
    Request r;
    r.trackId = rig.kit;
    r.clipIds = { c2 };
    auto tree = makeRenderSong (rig.song(), rig.only (r, Scope::withInserts));
    Song s (tree);
    auto kit = s.findTrack (rig.kit);
    expect (s.getTracks().size() == 2 && s.getMaster().isValid() && kit.isValid(), "only the source and a master");
    expect (! s.findTrack (other).isValid() && ! s.findTrack (rig.verb).isValid() && ! s.getMixBus().isValid(), "no other tracks, no mix bus, no FX buses");
    expect (kit.getOutput() == s.getMaster().getId() && kit.getStrip().getSends().empty(), "Q57: straight to the master, no sends");
    expect (std::abs (kit.getStrip().getFaderDb()) < 1e-9 && std::abs (kit.getStrip().getPan()) < 1e-9, "Q57: no fader or pan");
    expect (kit.getAutomation().empty(), "no fader automation either");
    expect (kit.getStrip().getInserts().size() == 1, "With inserts keeps the inserts");
    expect (s.getMaster().getStrip().getInserts().empty() && std::abs (s.getMaster().getStrip().getFaderDb()) < 1e-9, "a plain master (no Honor Roll)");
    expect (s.getPlayMode() == PlayMode::song, "Song mode, whatever the song was in");
    int clips = 0;
    for (auto& lane : kit.getLanes()) clips += (int) lane.getClips().size();
    expect (clips == 1 && s.findById (c2).isValid() && ! s.findById (c1).isValid(), "only the picked clips");

    auto clipOnly = Song (makeRenderSong (rig.song(), rig.only (r, Scope::clipOnly)));
    expect (clipOnly.findTrack (rig.kit).getStrip().getInserts().empty(), "Clip only leaves the inserts out");
    expect (rig.song().findTrack (rig.kit).getStrip().getInserts().size() == 1 && rig.song().getTracks().size() > 2, "the song itself is untouched");

    // A range is cut out of the track, so nothing after it rings into the tail.
    Request range;
    range.trackId = rig.kit;
    range.startTick = BAR / 2;
    range.endTick = BAR * 2 + BAR / 2;
    auto cut = Song (makeRenderSong (rig.song(), rig.only (range, Scope::withInserts)));
    juce::int64 first = std::numeric_limits<juce::int64>::max(), last = 0;
    for (auto& lane : cut.findTrack (rig.kit).getLanes())
        for (auto& c : lane.getClips())
        {
            first = juce::jmin (first, c.getStart());
            last = juce::jmax (last, c.getStart() + c.getLength());
        }
    expect (first == BAR / 2 && last == BAR * 2 + BAR / 2, "clips cut to the range (" + juce::String (first) + " to " + juce::String (last) + ")");

    // Vocal comp FX ranges stay live (not rendered) in a Clip only render.
    const auto vox = rig.ed.addTrack (TrackType::vocal, "Hook");
    rig.ed.recordPass (vox, { "Audio/Hook P1 T1.wav", "h1", 1, 480000 }, { { 0, 0, 480000 } }, rig.ed.allocatePass());
    const auto fx = rig.ed.addFxRange (vox, 0, 48000);
    rig.ed.setInsert (fx, 0, InsertType::vstrip);
    Request vr;
    vr.trackId = vox;
    auto vs = Song (makeRenderSong (rig.song(), rig.only (vr, Scope::clipOnly)));
    expect (vs.findTrack (vox).getFxRanges().empty() && vs.findTrack (vox).getStrip().getInserts().empty(), "vocal Clip only: no comp FX ranges, no VStrip");
    expect (! vs.findTrack (vox).getComp().empty(), "the comp plays as it is");
}

void testApplyNewTrack()
{
    std::printf ("Render in place: pattern clips to a new track, one undo step, Unrender\n");
    Rig rig;
    const auto c1 = rig.ed.addPatternClip (rig.laneOf (rig.kit), rig.beat, 0);
    const auto c2 = rig.ed.addPatternClip (rig.laneOf (rig.kit), rig.beat, BAR * 2);
    const auto c3 = rig.ed.addPatternClip (rig.laneOf (rig.kit), rig.beat, BAR * 4);
    rig.ed.setFader (rig.kit, -4.0);
    const auto sendId = rig.song().findTrack (rig.kit).getStrip().getSends().front().getId();
    rig.ed.setSendLevel (rig.kit, sendId, -10.0);
    rig.ed.addAutoLane (rig.kit, autom::ParamId::sendPrefix + sendId, {}, { { 0, -12.0 } });
    rig.doc->getUndoManager().clearUndoHistory();
    Request r;
    r.trackId = rig.kit;
    r.clipIds = { c1, c2 };
    auto p = rig.only (r, Scope::withInserts);
    const auto bar = rig.map().ticksToSamples (BAR);
    juce::String newTrack;
    auto res = apply (*rig.doc, p, rig.rendered ("Kit R1", bar * 3 + 24000, 2), &newTrack);
    expect (res.wasOk() && newTrack.isNotEmpty(), "applied: " + res.getErrorMessage());
    auto t = rig.song().findTrack (newTrack);
    auto kit = rig.song().findTrack (rig.kit);
    expect (rig.trackIndex (newTrack) == rig.trackIndex (rig.kit) + 1, "directly under the source");
    expect (t.getName() == "Kit render" && t.getType() == TrackType::audio && t.getColour() == kit.getColour(), "\"Kit render\", an Audio track, same colour");
    expect (t.getOutput() == kit.getOutput() && std::abs (t.getStrip().getFaderDb() + 4.0) < 1e-9, "same output and fader");
    auto sends = t.getStrip().getSends();
    expect (sends.size() == 1 && sends[0].getTarget() == rig.verb && std::abs (sends[0].getLevelDb() + 10.0) < 1e-9 && sends[0].getId() != sendId,
            "same sends, with their own ids");
    expect (t.getAutomation().size() == 1 && t.getAutomation()[0].getParam() == autom::ParamId::sendPrefix + sends[0].getId(),
            "the send's automation follows, pointing at the new send");
    expect (t.getStrip().getInserts().empty(), "With inserts: the inserts are in the render, not on the new track");
    auto clips = t.getLanes().front().getClips();
    expect (clips.size() == 2, "a clip per source clip");
    if (clips.size() == 2)
    {
        expect (clips[0].getLock() == LockMode::beat && clips[0].getStart() == 0 && clips[0].getLength() == bar && clips[0].getOffset() == 0,
                "clip edges match the source clips");
        const auto at2 = rig.map().ticksToSamples (BAR * 2);
        expect (clips[1].getStart() == BAR * 2 && clips[1].getOffset() == at2 && clips[1].getLength() == bar * 3 + 24000 - at2,
                "the last clip is long enough for the tail");
    }
    expect (Clip (rig.song().findById (c1)).isMuted() && Clip (rig.song().findById (c2)).isMuted() && ! Clip (rig.song().findById (c3)).isMuted(),
            "the rendered clips are muted on the source; the others keep playing");
    expect (! kit.isMuted() && t.isRender() && t.getRenderedFrom()["track"].toString() == rig.kit, "the render remembers its source");

    rig.doc->undoLast();
    bool fileGone = true;
    for (auto& f : rig.song().getAudioFiles()) fileGone = fileGone && f.getFile() != "Audio/Kit R1.wav";
    expect (! rig.song().findTrack (newTrack).isValid() && ! Clip (rig.song().findById (c1)).isMuted() && fileGone,
            "one undo step takes it all back");
    rig.doc->redoLast();

    auto u = rig.ed.unrender (newTrack);
    expect (u.wasOk() && ! rig.song().findTrack (newTrack).isValid(), "Unrender deletes the render's track");
    expect (! Clip (rig.song().findById (c1)).isMuted() && ! Clip (rig.song().findById (c2)).isMuted(), "and unmutes the source clips");
    rig.doc->undoLast();
    expect (rig.song().findTrack (newTrack).isValid() && Clip (rig.song().findById (c1)).isMuted(), "Unrender is one undo step");

    // Clip only on pattern clips: the inserts come along so it sounds the same.
    rig.ed.setInsert (rig.kit, 0, InsertType::vstrip);
    auto p2 = rig.only (r, Scope::clipOnly);
    juce::String t2;
    apply (*rig.doc, p2, rig.rendered ("Kit R2", bar * 3, 2), &t2);
    expect (rig.song().findTrack (t2).getStrip().getInserts().size() == 1
            && rig.song().findTrack (t2).getStrip().getInserts()[0].getId() != rig.song().findTrack (rig.kit).getStrip().getInserts()[0].getId(),
            "Clip only: the new track gets copies of the source's inserts");

    // The whole track: the source is muted, never deleted.
    Request whole;
    whole.trackId = rig.kit;
    juce::String t3;
    apply (*rig.doc, rig.only (whole, Scope::withInserts), rig.rendered ("Kit R3", bar * 5, 2), &t3);
    expect (rig.song().findTrack (rig.kit).isMuted() && rig.song().findTrack (rig.kit).isValid(), "the whole track: the source is muted, not deleted");
    rig.ed.unrender (t3);
    expect (! rig.song().findTrack (rig.kit).isMuted(), "Unrender unmutes it");

    // A range: clips across its edges are split, the parts inside muted.
    rig.ed.unrender (t2);
    rig.ed.unrender (newTrack);
    Request range;
    range.trackId = rig.kit;
    range.startTick = BAR / 2;
    range.endTick = BAR * 2 + BAR / 2;
    juce::String t4;
    auto rp = rig.only (range, Scope::withInserts);
    apply (*rig.doc, rp, rig.rendered ("Kit R4", rig.map().ticksToSamples (BAR * 2), 2), &t4);
    int mutedInside = 0, playingOutside = 0;
    for (auto& c : rig.song().findTrack (rig.kit).getLanes().front().getClips())
    {
        const auto sp = spanOf (c, rig.map());
        if (sp.start >= BAR / 2 && sp.end <= BAR * 2 + BAR / 2) mutedInside += c.isMuted() ? 1 : 0;
        else playingOutside += c.isMuted() ? 0 : 1;
    }
    expect (mutedInside >= 2 && playingOutside >= 2, "range: the parts inside are muted, the parts outside still play");
    auto clipsR = rig.song().findTrack (t4).getLanes().front().getClips();
    expect (clipsR.size() == 1 && clipsR[0].getStart() == BAR / 2, "range: one clip from the range start");
}

void testApplyReplaceAndTake()
{
    std::printf ("Render in place: audio clip replaced, vocal comp to a new take, Consolidate\n");
    Rig rig;
    const auto gtr = rig.ed.addTrack (TrackType::audio, "Gtr");
    const auto a = rig.audio ("gtr", 96000);
    const auto clip = rig.ed.addAudioClip (rig.laneOf (gtr), a, 2000, LockMode::time);
    rig.ed.setClipGain (clip, -6.0);
    rig.ed.setFade (clip, true, 480, 0.0);
    rig.ed.setClipGainLine (clip, juce::JSON::parse ("[[0, 0], [9000, -3]]"));
    rig.ed.setInsert (clip, 0, InsertType::vstrip);
    rig.doc->getUndoManager().clearUndoHistory();
    Request r;
    r.trackId = gtr;
    r.clipIds = { clip };
    auto res = apply (*rig.doc, rig.only (r, Scope::clipOnly), rig.rendered ("Gtr R1", 100000));
    Clip c (rig.song().findById (clip));
    expect (res.wasOk() && c.isValid(), "the clip keeps its id: " + res.getErrorMessage());
    expect (rig.song().findAudioFile (c.getSource()).getFile() == "Audio/Gtr R1.wav" && c.getOffset() == 0 && c.getLength() == 100000,
            "it plays the render from its start, with the tail");
    expect (c.getStart() == 2000 && c.getLock() == LockMode::time, "same place and lock mode");
    expect (std::abs (c.getGainDb()) < 1e-9 && ! c.hasGainLine() && ! c.hasClipFx() && c.getFadeIn().getLength() == 0, "gain, line, fades and clip FX are in the file now");
    rig.doc->undoLast();
    c = Clip (rig.song().findById (clip));
    expect (c.getSource() == a && std::abs (c.getGainDb() + 6.0) < 1e-9 && c.hasClipFx() && c.hasGainLine(), "undo: the original clip, every edit back");
    expect (rig.song().findAudioFile (a).isValid(), "the original audio stays in the pool");

    // Vocal comp, Clip only: a new take swiped in over the range.
    const auto vox = rig.ed.addTrack (TrackType::vocal, "Hook");
    const auto pass = rig.ed.allocatePass();
    const auto takes = rig.ed.recordPass (vox, { "Audio/Hook P1 T1.wav", "h1", 1, 480000 }, { { 0, 0, 480000 } }, pass);
    Request vr;
    vr.trackId = vox;
    vr.startTick = rig.map().samplesToTicks (96000);
    vr.endTick = rig.map().samplesToTicks (192000);
    auto vp = rig.only (vr, Scope::clipOnly);
    juce::String take;
    apply (*rig.doc, vp, rig.rendered ("Hook R1", vp.end - vp.start), nullptr, &take);
    auto track = rig.song().findTrack (vox);
    expect (take.isNotEmpty() && track.getTakes().size() == 2, "a new take; the old take is still there");
    Take tk (track.state.getChildWithName (P::takes).getChildWithProperty (P::id, take));
    expect (tk.getName() == "T2 render", "named after its number: \"" + tk.getName() + "\"");
    const auto comp = track.getComp();
    const int mid = Comp::segmentAt (comp, 150000), before = Comp::segmentAt (comp, 50000);
    expect (mid >= 0 && comp[(size_t) mid].take == take && before >= 0 && comp[(size_t) before].take == takes[0],
            "the new take plays over the range, the old one around it");

    // Vocal With inserts over a range: a new track; the comp goes silent there; Unrender restores it.
    juce::String vt;
    auto vip = rig.only (vr, Scope::withInserts);
    apply (*rig.doc, vip, rig.rendered ("Hook R2", vip.end - vip.start + 4800), &vt);
    auto c2 = rig.song().findTrack (vox).getComp();
    const int m2 = Comp::segmentAt (c2, 150000);
    expect (vt.isNotEmpty() && (m2 < 0 || c2[(size_t) m2].take.isEmpty()), "the source comp is silent over the rendered range");
    rig.ed.unrender (vt);
    c2 = rig.song().findTrack (vox).getComp();
    const int m3 = Comp::segmentAt (c2, 150000);
    expect (m3 >= 0 && c2[(size_t) m3].take == take, "Unrender puts the comp back over that range");

    // Consolidate: three pieces on one lane become one clip; gaps become silence.
    const auto drums = rig.ed.addTrack (TrackType::audio, "Loop");
    const auto la = rig.audio ("loop", 48000);
    const auto p1 = rig.ed.addAudioClip (rig.laneOf (drums), la, 0, LockMode::time);
    const auto p2 = rig.ed.addAudioClip (rig.laneOf (drums), la, 60000, LockMode::time);
    const auto p3 = rig.ed.addAudioClip (rig.laneOf (drums), la, 120000, LockMode::time);
    Request cr;
    cr.trackId = drums;
    cr.clipIds = { p1, p2, p3 };
    cr.consolidate = true;
    expect (canConsolidate (rig.song(), cr), "audio clips can be consolidated");
    auto cp = rig.only (cr, Scope::clipOnly);
    expect (cp.outcome == Outcome::consolidate && cp.start == 0 && cp.end == 168000 && ! cp.tail, "one render over the pieces, no tail");
    rig.doc->getUndoManager().clearUndoHistory();
    apply (*rig.doc, cp, rig.rendered ("Loop R1", 168000));
    auto left = rig.song().findTrack (drums).getLanes().front().getClips();
    expect (left.size() == 1 && left[0].getStart() == 0 && left[0].getLength() == 168000, "one clip covers them all");
    rig.doc->undoLast();
    expect (rig.song().findTrack (drums).getLanes().front().getClips().size() == 3, "undo brings the pieces back");
}

void testSaved()
{
    std::printf ("Render in place: a render's track keeps its source across save and open\n");
    Rig rig;
    const auto c1 = rig.ed.addPatternClip (rig.laneOf (rig.kit), rig.beat, 0);
    Request r;
    r.trackId = rig.kit;
    r.clipIds = { c1 };
    juce::String t;
    apply (*rig.doc, rig.only (r, Scope::withInserts), rig.rendered ("Kit R1", 96000, 2), &t);
    auto parent = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("campus-render-tests");
    parent.deleteRecursively();
    parent.createDirectory();
    juce::File folder;
    SongFolder::create (parent, "Render", folder);
    SongFolder sf (folder);
    expect (sf.save (*rig.doc, "Campus tests").wasOk(), "saved");
    auto loaded = SongFolder::loadFile (sf.getSessionFile());
    expect (loaded.result.wasOk(), "opened");
    if (loaded.result.failed()) return;
    auto back = loaded.doc->getSong().findTrack (t);
    expect (back.isRender() && back.getRenderedFrom()["track"].toString() == rig.kit, "renderedFrom survives the file");
    auto* clips = back.getRenderedFrom()["clips"].getArray();
    expect (clips != nullptr && clips->size() == 1 && (*clips)[0].toString() == c1, "with the clips it muted");
    SongEditor ed (*loaded.doc);
    expect (ed.unrender (t).wasOk() && ! Clip (loaded.doc->getSong().findById (c1)).isMuted(), "Unrender works after reopening");
    expect (sf.newRenderFile ("Kit").getFileName() == "Kit R1.wav", "files are named <Track> R<n>.wav");
    sf.getSubfolder ("Audio").createDirectory();
    sf.getSubfolder ("Audio").getChildFile ("Kit R1.wav").create();
    expect (sf.newRenderFile ("Kit").getFileName() == "Kit R2.wav", "never replacing an existing file");
    parent.deleteRecursively();
}
} // namespace

void runRenderTests (int& checks, int& failures)
{
    gChecks = &checks;
    gFailures = &failures;
    testPlans();
    testRenderSong();
    testApplyNewTrack();
    testApplyReplaceAndTake();
    testSaved();
}
