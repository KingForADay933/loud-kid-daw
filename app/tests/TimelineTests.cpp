// LKA Campus timeline tests (Spec 9): view, snap, tools, smart-tool zones, every arrangement
// edit and its undo, automatic crossfades, and the silent transport. AGPLv3.
// Headless; run in CI and on any PC.
#include "NewSong.h"
#include "StubTransport.h"
#include "TimelineEdits.h"
#include "ClipGain.h"
#include "Tools.h"
#include <cstdio>

using namespace campus;

int runPatternTests (int& checks, int& failures); // PatternTests.cpp
int runMidiRecordTests (int& checks, int& failures); // MidiRecordTests.cpp (Spec 16)
int runVocalTests (int& checks, int& failures);   // VocalTests.cpp
void testMixer (int& checks, int& failures);   // MixerTests.cpp (Spec 10)

namespace
{
int failures = 0, checks = 0;

void expect (bool ok, const juce::String& what)
{
    ++checks;
    if (! ok)
    {
        ++failures;
        std::printf ("  [FAIL] %s\n", what.toRawUTF8());
    }
}

template <typename A, typename B>
void expectEq (const A& a, const B& b, const juce::String& what)
{
    bool equal;
    if constexpr (std::is_floating_point_v<A> || std::is_floating_point_v<B>)
        equal = std::abs ((double) a - (double) b) < 1.0e-9;
    else
        equal = a == b;
    expect (equal, what + " (got " + juce::String (a) + ", wanted " + juce::String (b) + ")");
}

void section (const char* name) { std::printf ("%s\n", name); }

constexpr juce::int64 Q = ticksPerQuarter;
constexpr juce::int64 BAR = Q * 4;

struct Fixture
{
    std::unique_ptr<SongDocument> doc = createNewSong();
    SongEditor ed { *doc };
    TimelineEditor tl { *doc };
    TempoMap map = doc->getSong().getTempoMap();
    juce::String kit, kitLane, beat1, audioTrack, audioLane, audio2Track, audio2Lane, wav;

    Fixture()
    {
        auto s = doc->getSong();
        kit = s.getTracks().front().getId();
        kitLane = tl.firstLaneOf (kit);
        beat1 = s.getPatterns().front().getId();
        ed.setPatternBars (beat1, 1);   // these tests count in one-bar loops
        audioTrack = ed.addTrack (TrackType::audio, "Gtr");
        audioLane = tl.firstLaneOf (audioTrack);
        audio2Track = ed.addTrack (TrackType::audio, "Gtr 2");
        audio2Lane = tl.firstLaneOf (audio2Track);
        // 8 bars of audio at 140 BPM, 48 kHz.
        wav = ed.addAudioFile ({ "Audio/loop.wav", "abc", 1, map.ticksToSamples (BAR * 8) });
        doc->getUndoManager().clearUndoHistory();
    }

    Clip clip (const juce::String& id) const { return Clip (tl.findClip (id)); }
    ClipSpan span (const juce::String& id) const { return spanOf (clip (id), map); }
    int countSteps() const
    {
        // UndoManager has no direct count; step back through it on a copy of the state.
        auto& um = doc->getUndoManager();
        int n = 0;
        while (um.canUndo()) { um.undo(); ++n; }
        for (int i = 0; i < n; ++i) um.redo();
        return n;
    }
    /** Audio clip occupying [startBar, startBar + lengthBars) on a lane, trimmed to that length. */
    juce::String audioClip (const juce::String& lane, double startBar, double lengthBars)
    {
        auto id = tl.placeClip (lane, wav, (juce::int64) (startBar * BAR));
        tl.trimEnd (id, (juce::int64) ((startBar + lengthBars) * BAR));
        return id;
    }
    juce::int64 fadeIn (const juce::String& id) const { return clip (id).getFadeIn().getLength(); }
    juce::int64 fadeOut (const juce::String& id) const { return clip (id).getFadeOut().getLength(); }
};

// ---- View and snap -------------------------------------------------------------------------

void testView()
{
    section ("View: zoom, scroll, quick zoom levels");
    TimelineView v;
    v.setWidth (1000);
    v.setPixelsPerTick (0.1);
    v.setScrollTick (0);
    expectEq (v.tickToX (1000), 100.0, "tick to x");
    expectEq (v.xToTick (100), 1000.0, "x to tick");

    const double before = v.xToTick (400);
    v.zoomAround (2.0, 400);
    expect (std::abs (v.xToTick (400) - before) < 1e-6, "zoom keeps the tick under the mouse");
    expectEq (v.getPixelsPerTick(), 0.2, "zoom factor applied");

    v.setPixelsPerTick (1000.0);
    expectEq (v.getPixelsPerTick(), TimelineView::maxPixelsPerTick, "zoom in is limited");
    v.setScrollTick (-50);
    expectEq (v.getScrollTick(), 0.0, "cannot scroll before the song start");

    v.showBars (4, BAR, 0);
    expect (std::abs ((v.xToTick (1000) - v.getScrollTick()) - 4.0 * BAR) < 1.0, "Shift+2 shows about 4 bars");
    v.showBars (16, BAR, BAR * 40);
    expect (v.tickToX (BAR * 40) >= 0 && v.tickToX (BAR * 40) <= 1000, "quick zoom keeps the playhead on screen");
    expectEq ((juce::int64) v.getScrollTick() % BAR, (juce::int64) 0, "quick zoom starts on a bar line");

    v.showRange (BAR * 2, BAR * 6);
    expect (v.tickToX (BAR * 2) >= 0 && v.tickToX (BAR * 6) <= 1000, "zoom to selection fits it");
    expectEq (quickZoomBars[0], 1, "Shift+1 = 1 bar");
    expectEq (quickZoomBars[2], 16, "Shift+3 = 16 bars");

    section ("Snap: grid follows zoom");
    expectEq (autoGridTicks (0.2, BAR), Q / 4, "zoomed in: 1/16");
    expectEq (autoGridTicks (0.02, BAR), Q, "middle: beats");
    expectEq (autoGridTicks (0.005, BAR), BAR, "zoomed out: bars");
    expectEq (autoGridTicks (0.0005, BAR), BAR * 8, "far out: groups of bars");
    SnapSetting s;
    expectEq (s.snap (Q * 3 + 100, Q, false), Q * 3, "rounds down");
    expectEq (s.snap (Q * 3 + 500, Q, false), Q * 4, "rounds up");
    expectEq (s.snap (Q * 3 + 500, Q, true), Q * 3 + 500, "Alt turns snap off");
    s.enabled = false;
    expectEq (s.snap (Q * 3 + 500, Q, false), Q * 3 + 500, "snap off");
    expectEq (s.snap (-300, Q, false), (juce::int64) 0, "never before 0");
    s = {};
    s.fixedTicks = Q / 2;
    expectEq (s.gridTicks (0.0001, BAR), Q / 2, "fixed snap size ignores zoom");
    expectEq (SnapSetting::floorTo (-1, Q), -Q, "floor of negative");
    expectEq (gridName (Q / 4, BAR), juce::String ("1/16"), "grid name 1/16");
    expectEq (gridName (BAR, BAR), juce::String ("Bar"), "grid name bar");
    expectEq (gridName (BAR * 4, BAR), juce::String ("4 bars"), "grid name 4 bars");

    TempoMap map (140, 48000);
    expectEq (formatBarsBeats (0, map), juce::String ("1.1.1"), "song start reads 1.1.1");
    expectEq (formatBarsBeats (BAR * 2 + Q + Q / 4, map), juce::String ("3.2.2"), "bars.beats.sixteenths");
    expectEq (formatTime (48000 * 67 + 24000, 48000), juce::String ("1:07.5"), "minutes:seconds");
}

// ---- Tools ---------------------------------------------------------------------------------

void testTools()
{
    section ("Tools: FL letters, Draw default, hold to borrow");
    const char keys[] { 'P', 'B', 'C', 'S', 'T', 'D', 'E', 'Y', 'W' };
    for (size_t i = 0; i < std::size (allTools); ++i)
    {
        expectEq (juce::String::charToString (keyFor (allTools[i])), juce::String::charToString (keys[i]), "tool letter " + nameOf (allTools[i]));
        expect (toolForKey ((juce::juce_wchar) keys[i]) == allTools[i], "letter picks " + nameOf (allTools[i]));
        expect (toolForKey ((juce::juce_wchar) juce::CharacterFunctions::toLowerCase ((juce::juce_wchar) keys[i])) == allTools[i], "lower-case letter too");
    }
    expect (! toolForKey ('Q').has_value(), "Q is not a tool");

    ToolSwitcher sw;
    expect (sw.getActive() == Tool::draw, "Draw is the default");
    sw.keyDown (Tool::slice, 1000);
    expect (sw.getActive() == Tool::slice && sw.isHolding(), "held key switches while held");
    sw.keyUp (Tool::slice, 1100);
    expect (sw.getActive() == Tool::slice && ! sw.isHolding(), "a quick tap switches for good");
    sw.keyDown (Tool::erase, 2000);
    sw.noteMouseUsed();
    sw.keyUp (Tool::erase, 2100);
    expect (sw.getActive() == Tool::slice, "hold C, cut, let go: back to the previous tool");
    sw.keyDown (Tool::mute, 3000);
    sw.keyUp (Tool::mute, 3000 + ToolSwitcher::holdMs + 50);
    expect (sw.getActive() == Tool::slice, "a long hold also goes back");
    sw.keyDown (Tool::smart, 4000);
    sw.keyDown (Tool::smart, 4050); // key repeat
    sw.keyUp (Tool::smart, 4100);
    expect (sw.getCurrent() == Tool::smart, "key repeat does not turn a tap into a hold");

    section ("Smart tool zones (6 px trim, 10 px fade corners, upper/lower half)");
    juce::Rectangle<float> clip (100, 10, 200, 60);
    expect (zoneAt (clip, { 103, 50 }, true) == ClipZone::trimStart, "left edge trims");
    expect (zoneAt (clip, { 297, 50 }, true) == ClipZone::trimEnd, "right edge trims");
    expect (zoneAt (clip, { 105, 15 }, true) == ClipZone::fadeIn, "top-left corner fades in");
    expect (zoneAt (clip, { 295, 15 }, true) == ClipZone::fadeOut, "top-right corner fades out");
    expect (zoneAt (clip, { 105, 15 }, false) == ClipZone::trimStart, "pattern clips have no fade corners");
    expect (zoneAt (clip, { 200, 20 }, true) == ClipZone::upperHalf, "upper half");
    expect (zoneAt (clip, { 200, 60 }, true) == ClipZone::lowerHalf, "lower half");
    expect (zoneAt (clip, { 108, 50 }, true) == ClipZone::lowerHalf, "7 px in is the body");
    juce::Rectangle<float> narrow (100, 10, 20, 60);
    expect (zoneAt (narrow, { 110, 60 }, true) == ClipZone::lowerHalf, "a narrow clip keeps a move zone");
    expect (zoneAt (narrow, { 100.5f, 60 }, true) == ClipZone::trimStart, "and still has trim edges");

    section ("A drawn fade is grabbed again by its length handle");
    for (float height : { 14.0f, 33.0f, 60.0f, 300.0f }) // low lanes, take lanes, tall tracks
    {
        const auto at = " at " + juce::String ((int) height) + " px";
        juce::Rectangle<float> c (100, 10, 200, height);
        const FadeWidths fades { 60, 50 };
        expect (zoneAt (c, { 160, 14 }, fades) == ClipZone::fadeIn, "the end of the fade-in" + at);
        expect (zoneAt (c, { 153, 14 }, fades) == ClipZone::fadeIn && zoneAt (c, { 167, 14 }, fades) == ClipZone::fadeIn, "either side of it" + at);
        expect (zoneAt (c, { 250, 14 }, fades) == ClipZone::fadeOut, "the start of the fade-out" + at);
        expect (zoneAt (c, { 130, 14 }, fades) != ClipZone::fadeIn, "not the middle of the fade" + at);
        expect (zoneAt (c, { 160, 10 + height * 0.75f }, fades) == ClipZone::lowerHalf, "the body under the handle stays the body" + at);
        expect (zoneAt (c, { 160, 14 }, FadeWidths {}) == ClipZone::upperHalf, "no fade, no handle" + at);
        expect (zoneAt (c, { 104, 14 }, FadeWidths {}) == ClipZone::fadeIn, "the corner still starts a fade" + at);
    }
    expect (zoneAt (clip, { 297, 14 }, FadeWidths { 200, 0 }) == ClipZone::fadeIn, "a fade-in over the whole clip can be pulled back");
    expect (zoneAt (clip, { 103, 14 }, FadeWidths { 0, 200 }) == ClipZone::fadeOut, "so can a fade-out");
    expect (zoneAt (clip, { 197, 14 }, FadeWidths { 100, 100 }) == ClipZone::fadeIn, "fades that meet: the fade-in from its side");
    expect (zoneAt (clip, { 203, 14 }, FadeWidths { 100, 100 }) == ClipZone::fadeOut, "and the fade-out from its side");
    expect (zoneAt (clip, { 191, 14 }, FadeWidths { 90, 98 }) == ClipZone::fadeIn, "close together: the nearer one");
    expect (zoneAt (clip, { 103, 50 }, FadeWidths { 3, 0 }) == ClipZone::trimStart, "a short fade leaves the edge to trim");

    expect (actionOnClip (Tool::smart, ClipZone::upperHalf) == ClipAction::selectRange, "Smart upper half selects");
    expect (actionOnClip (Tool::smart, ClipZone::lowerHalf) == ClipAction::move, "Smart lower half moves");
    for (auto t : allTools)
    {
        expect (actionOnClip (t, ClipZone::trimStart) == ClipAction::trimStart, "edges trim in " + nameOf (t));
        expect (actionOnClip (t, ClipZone::fadeOut) == ClipAction::fadeOut, "corners fade in " + nameOf (t));
    }
    expect (actionOnClip (Tool::draw, ClipZone::upperHalf) == ClipAction::move, "Draw moves clips");
    expect (actionOnClip (Tool::slice, ClipZone::lowerHalf) == ClipAction::slice, "Slice cuts");
    expect (actionOnClip (Tool::erase, ClipZone::lowerHalf) == ClipAction::erase, "Delete deletes");
    expect (actionOnEmpty (Tool::draw, false) == ClipAction::move, "Draw on empty places a clip");
    expect (actionOnEmpty (Tool::draw, true) == ClipAction::paint, "Shift-drag on empty paints, in Draw");
    expect (actionOnEmpty (Tool::smart, false) == ClipAction::selectRange, "Smart on empty selects a range");
}

// ---- Edits ---------------------------------------------------------------------------------

void testPlaceAndMove()
{
    section ("Placing and moving clips");
    Fixture f;
    auto p = f.tl.placeClip (f.kitLane, f.beat1, BAR * 2);
    expect (p.isNotEmpty(), "Draw places Beat 1 on the Kit");
    expectEq (f.span (p).start, BAR * 2, "where it was placed");
    expect (f.tl.placeClip (f.audioLane, f.beat1, 0).isEmpty(), "a pattern clip refuses another track (M2)");
    expectEq (f.countSteps(), 1, "one placement is one undo step");

    auto a = f.tl.placeClip (f.audioLane, f.wav, BAR);
    expect (f.clip (a).getLock() == LockMode::beat, "placed audio is beat-locked");
    expect (f.tl.moveClips ({ { a, BAR * 3, f.audio2Lane } }).wasOk(), "audio moves to another track");
    expectEq (f.clip (a).state.getParent().getParent()[P::id].toString(), f.audio2Lane, "now on the other lane");
    expectEq (f.span (a).start, BAR * 3, "and at the new time");
    expect (f.tl.moveClips ({ { p, BAR, f.audioLane } }).failed(), "a pattern clip cannot be dragged off its track");
    expectEq (f.span (p).start, BAR * 2, "a refused move changes nothing for that clip");

    f.doc->getUndoManager().clearUndoHistory();
    auto b = f.tl.placeClip (f.audioLane, f.wav, 0);
    f.doc->getUndoManager().clearUndoHistory();
    f.tl.moveClips ({ { a, BAR * 5, {} }, { b, BAR * 4, {} } });
    expectEq (f.countSteps(), 1, "moving several clips is one undo step");
    f.doc->undoLast();
    expectEq (f.span (a).start, BAR * 3, "undo puts them back");
    expectEq (f.span (b).start, (juce::int64) 0, "both of them");

    auto copies = f.tl.copyClips ({ { p, BAR * 6, {} } });
    expectEq (copies.size(), 1, "Shift-drag makes a copy");
    expect (f.clip (copies[0]).getSource() != f.beat1, "with the link toggle off, the copy gets its own pattern");
    f.ed.setPatternLink (true);
    auto linked = f.tl.copyClips ({ { p, BAR * 8, {} } });
    expectEq (f.clip (linked[0]).getSource(), f.beat1, "with the link toggle on, the copy shares the pattern");
    expect (f.tl.copyClips ({ { p, BAR * 9, f.audioLane } }).isEmpty(), "a pattern copy cannot land on another track");

    auto time = f.tl.placeClip (f.audioLane, f.wav, BAR * 10);
    f.ed.setClipLock (time, LockMode::time);
    f.tl.moveClips ({ { time, BAR * 11, {} } });
    expectEq (f.clip (time).getStart(), f.map.ticksToSamples (BAR * 11), "time-locked clips store samples");
    expectEq (f.span (time).start, BAR * 11, "but move in the same beat grid");

    section ("Paint lays copies back to back");
    Fixture g;
    auto made = g.tl.paint (g.kitLane, g.beat1, 0, BAR * 3 + 10);
    expectEq (made.size(), 4, "four one-bar clips over bars 1-4");
    expectEq (g.span (made[3]).start, BAR * 3, "back to back");
    expectEq (g.tl.paint (g.kitLane, g.beat1, 0, BAR * 3).size(), 0, "painting over clips adds nothing");
}

void testCrossfades()
{
    section ("Automatic crossfades (overlap = equal-power crossfade, touching = none)");
    Fixture f;
    auto a = f.audioClip (f.audioLane, 0, 2);
    auto b = f.audioClip (f.audioLane, 2, 2);
    expectEq (f.fadeOut (a), (juce::int64) 0, "touching clips get no fade");
    expectEq (f.fadeIn (b), (juce::int64) 0, "on either side");

    f.doc->getUndoManager().clearUndoHistory();
    f.tl.moveClips ({ { b, BAR * 2 - Q, {} } });
    const auto overlap = f.map.ticksToSamples (BAR * 2) - f.map.ticksToSamples (BAR * 2 - Q);
    expectEq (f.fadeOut (a), overlap, "overlap: fade-out as long as the overlap");
    expectEq (f.fadeIn (b), overlap, "overlap: fade-in as long as the overlap");
    expect (! f.clip (a).getFadeOut().isManual(), "an automatic crossfade");
    expectEq (f.countSteps(), 1, "the move and its crossfade are one undo step");

    f.tl.trimEnd (a, BAR * 2 + Q);
    const auto bigger = f.map.ticksToSamples (BAR * 2 + Q) - f.map.ticksToSamples (BAR * 2 - Q);
    expectEq (f.fadeIn (b), bigger, "trimming over the other clip updates it");

    f.tl.moveClips ({ { b, BAR * 6, {} } });
    expectEq (f.fadeOut (a), (juce::int64) 0, "moving apart removes the automatic crossfade");
    expectEq (f.fadeIn (b), (juce::int64) 0, "on both clips (no automatic edge fades)");

    f.tl.setFadeLength (a, false, Q / 2);
    expect (f.clip (a).getFadeOut().isManual(), "a dragged fade is manual");
    f.tl.moveClips ({ { b, BAR * 2, {} } });
    expectEq (f.fadeOut (a), f.map.ticksToSamples (Q / 2), "a manual fade keeps its shape when clips move");
    expect (f.fadeIn (b) > 0, "the other side is still automatic");
    f.tl.resetFades (a);
    expect (! f.clip (a).getFadeOut().isManual(), "Reset fades makes it automatic again");
    expectEq (f.fadeOut (a), f.fadeIn (b), "and it matches the overlap again");

    f.tl.setFadeCurve (b, true, 0.7);
    expect (std::abs (f.clip (b).getFadeIn().getCurve() - 0.7) < 1e-9, "the curve dot sets the curve");
    f.tl.setFadeCurve (b, true, 5.0);
    expect (std::abs (f.clip (b).getFadeIn().getCurve() - 1.0) < 1e-9, "curve is limited to -1..1");

    auto other = f.audioClip (f.audio2Lane, 1, 2);
    expectEq (f.fadeIn (other), (juce::int64) 0, "clips on different tracks never crossfade");

    section ("F: crossfade a joint inside a range");
    Fixture g;
    auto c1 = g.audioClip (g.audioLane, 0, 2);
    auto c2 = g.tl.placeClip (g.audioLane, g.wav, 0);
    g.tl.trimStart (c2, BAR * 2);
    g.tl.trimEnd (c2, BAR * 4);
    expectEq (g.fadeOut (c1), (juce::int64) 0, "before: the clips only touch");
    expectEq (g.tl.crossfadeRange ({ BAR * 2 - Q, BAR * 2 + Q, { g.audioTrack } }), 1, "one joint crossfaded");
    expectEq (g.fadeOut (c1), g.map.ticksToSamples (BAR * 2 + Q) - g.map.ticksToSamples (BAR * 2 - Q), "each extends into the other");
    expectEq (g.fadeIn (c2), g.fadeOut (c1), "same length on both sides");
    expectEq (g.tl.crossfadeRange ({ BAR * 5, BAR * 6, { g.audioTrack } }), 0, "no joint in the range: nothing");
}

void testTrimSlipSplit()
{
    section ("Trim, slip, split, heal");
    Fixture f;
    auto a = f.tl.placeClip (f.audioLane, f.wav, BAR * 2);
    f.tl.trimStart (a, BAR);
    expectEq (f.span (a).start, BAR * 2, "audio can't be revealed before the file's start");
    f.tl.trimStart (a, BAR * 3);
    expectEq (f.span (a).start, BAR * 3, "trim start hides audio");
    expectEq (f.clip (a).getOffset(), f.map.ticksToSamples (BAR * 3) - f.map.ticksToSamples (BAR * 2), "and moves the offset with it");
    f.tl.trimStart (a, BAR * 2);
    expectEq (f.span (a).start, BAR * 2, "trimming back reveals the hidden audio");
    expectEq (f.clip (a).getOffset(), (juce::int64) 0, "back to offset 0");
    f.tl.trimEnd (a, BAR * 20);
    expectEq (f.span (a).end, BAR * 10, "audio can't run past the file's end");
    f.tl.trimEnd (a, BAR * 4);
    expectEq (f.span (a).end, BAR * 4, "trim end");

    f.tl.slip (a, -Q);
    expectEq (f.clip (a).getOffset(), f.map.ticksToSamples (Q), "slip slides the audio under the clip");
    expectEq (f.span (a).start, BAR * 2, "the edges stay put");
    f.tl.slip (a, BAR * 50);
    expectEq (f.clip (a).getOffset(), (juce::int64) 0, "slip stops at the file's start");

    auto p = f.tl.placeClip (f.kitLane, f.beat1, 0);
    f.tl.trimEnd (p, BAR * 3);
    expectEq (f.span (p).length(), BAR * 3, "a pattern clip can run longer than its pattern (it repeats)");
    f.tl.trimStart (p, Q);
    expectEq (f.clip (p).getOffset(), Q, "trimming a pattern clip's left edge starts it partway in");
    f.tl.slip (p, Q * 2);
    expectEq (f.clip (p).getOffset(), BAR - Q, "pattern slip wraps around the pattern");

    section ("Split (Ctrl+E) and heal (Ctrl+H)");
    Fixture g;
    auto c = g.tl.placeClip (g.audioLane, g.wav, BAR);
    g.tl.trimEnd (c, BAR * 5);
    g.tl.setFadeLength (c, true, Q);
    g.doc->getUndoManager().clearUndoHistory();
    auto right = g.tl.splitClipsAt ({ c }, BAR * 3 + Q);
    expectEq (right.size(), 1, "one split");
    expectEq (g.countSteps(), 1, "split is one undo step");
    expectEq (g.span (c).end, BAR * 3 + Q, "left piece ends at the cut");
    expectEq (g.span (right[0]).start, BAR * 3 + Q, "right piece starts there");
    expectEq (g.span (right[0]).end, BAR * 5, "and ends where the clip did");
    expectEq (g.clip (right[0]).getOffset(), g.clip (c).getLength(), "the right piece plays on from the cut");
    expectEq (g.fadeOut (c), (juce::int64) 0, "the cut plays exactly as cut (no edge fade)");
    expectEq (g.fadeIn (right[0]), (juce::int64) 0, "on both sides");
    expectEq (g.fadeIn (c), g.map.ticksToSamples (Q), "the drawn fade-in stays on the left piece");
    expect (g.tl.splitClipsAt ({ c }, BAR * 9).isEmpty(), "splitting outside the clip does nothing");

    expectEq (g.tl.heal ({ c, right[0] }), 1, "heal joins the pieces");
    expectEq (g.span (c).end, BAR * 5, "back to one clip");
    expect (! g.tl.findClip (right[0]).isValid(), "the right piece is gone");

    auto pp = g.tl.placeClip (g.kitLane, g.beat1, 0);
    g.tl.trimEnd (pp, BAR * 2);
    auto pr = g.tl.splitTracksAt ({ g.kit }, BAR);
    expectEq (pr.size(), 1, "split with no clip selected cuts the track at the playhead");
    expectEq (g.clip (pr[0]).getSource(), g.beat1, "both halves still play Beat 1");
    expectEq (g.clip (pr[0]).getOffset(), BAR, "the right half starts a bar in");
    expectEq (g.tl.heal ({ pp, pr[0] }), 1, "pattern pieces heal too");

    auto t1 = g.tl.placeClip (g.audio2Lane, g.wav, 0);
    auto t2 = g.tl.placeClip (g.audio2Lane, g.wav, BAR * 8);
    expectEq (g.tl.heal ({ t1, t2 }), 0, "two separate copies of a file don't heal");
}

void testClipGain()
{
    section ("Clip gain (Spec 17): level mapping, nudge keys, range gain, split, insert time");
    expectEq (clipgain::dbToFrac (0.0), 0.75, "0 dB sits at three quarters of the clip");
    expectEq (clipgain::dbToFrac (36.0), 1.0, "+36 dB at the top");
    expectEq (clipgain::dbToFrac (-144.0), 0.0, "-144 dB at the bottom");
    bool roundTrip = true;
    for (double db : { -60.0, -12.0, -3.0, 0.0, 6.0, 24.0 })
        roundTrip = roundTrip && std::abs (clipgain::fracToDb (clipgain::dbToFrac (db)) - db) < 1.0e-6;
    expect (roundTrip, "levels map back from their height");
    expect (clipgain::readout (-2.0) == "-2.0 dB" && clipgain::readout (3.5) == "+3.5 dB" && clipgain::readout (0.0) == "0.0 dB",
            "readout text: " + clipgain::readout (-2.0) + ", " + clipgain::readout (3.5));

    Fixture f;
    auto a = f.audioClip (f.audioLane, 0, 4);
    auto b = f.audioClip (f.audio2Lane, 0, 4);
    f.doc->getUndoManager().clearUndoHistory();
    expectEq (clipgain::nudgeClips (*f.doc, { a, b }, 1.0), 2, "Ctrl+Shift+Up nudges every selected clip");
    expectEq (f.clip (a).getGainDb(), 1.0, "by 1 dB");
    expectEq (f.countSteps(), 1, "as one undo step");
    clipgain::nudgeClips (*f.doc, { a }, -2.0);
    expectEq (f.clip (a).getGainDb(), -1.0, "and down");

    // A range: the line moves inside it only.
    const auto ramp = (juce::int64) 480;
    expectEq (clipgain::nudgeRange (*f.doc, { BAR, BAR * 2, { f.audioTrack } }, -6.0, ramp), 1, "the range reaches one clip");
    const auto line = gain::fromVar (f.clip (a).getGainLine());
    const auto inside = f.map.ticksToSamples (BAR + BAR / 2), outside = f.map.ticksToSamples (BAR * 3);
    expectEq (gain::valueAt (line, (double) inside), -6.0, "inside the range: -6 dB on the line");
    expectEq (gain::valueAt (line, (double) outside), 0.0, "outside it: untouched");
    expectEq (clipgain::totalDbAt (f.clip (a), inside), -7.0, "clip gain and line add up");

    // A split keeps the line where the audio is (file samples), on both halves.
    auto right = f.tl.splitClipsAt ({ a }, BAR + BAR / 2);
    expect (right.size() == 1 && f.clip (right[0]).hasGainLine(), "both halves keep the line");
    expectEq (clipgain::totalDbAt (f.clip (right[0]), inside + 100), -7.0, "the right half plays its part of the line");

    // Clip FX follow a copy; comp FX ranges move with insert time.
    SongEditor ed (*f.doc);
    expect (ed.setInsert (b, 0, InsertType::vstrip).isNotEmpty(), "clip FX on an audio track's clip");
    auto copies = f.tl.duplicate ({ b });
    expect (copies.size() == 1 && f.clip (copies[0]).hasClipFx()
                && insertsOf (f.clip (copies[0]).state).front().getId() != insertsOf (f.clip (b).state).front().getId(),
            "a duplicate gets its own copy of the clip FX");

    const auto vox = ed.addVocalBooth ("Vox", "in1", false, false);
    const auto range = ed.addFxRange (vox, f.map.ticksToSamples (BAR * 2), f.map.ticksToSamples (BAR));
    ed.setInsert (range, 0, InsertType::vstrip);
    f.tl.insertTime (BAR, BAR);
    expectEq (FxRange (f.doc->getSong().findById (range)).getStart(),
              f.map.ticksToSamples (BAR * 2) + f.map.ticksToSamples (BAR * 2) - f.map.ticksToSamples (BAR), "insert time moves comp FX ranges after it");
    f.tl.deleteTime (BAR * 2 + BAR / 2, BAR * 4 + BAR / 2);
    expect (! f.doc->getSong().findById (range).isValid(), "delete time over a whole range removes it");
}

void testRangeEdits()
{
    section ("Range edits: delete, duplicate, split, never ripple");
    Fixture f;
    auto a = f.audioClip (f.audioLane, 0, 4);
    auto p = f.tl.placeClip (f.kitLane, f.beat1, 0);
    f.tl.trimEnd (p, BAR * 4);
    f.doc->getUndoManager().clearUndoHistory();
    f.tl.deleteRange ({ BAR, BAR * 2, { f.audioTrack, f.kit } });
    expectEq (f.countSteps(), 1, "deleting a range is one undo step");
    expectEq (f.span (a).end, BAR, "the left part stays");
    auto clipsAfter = Lane (f.doc->getSong().findById (f.audioLane)).getClips();
    expectEq ((int) clipsAfter.size(), 2, "the right part stays too");
    expectEq (spanOf (clipsAfter.back(), f.map).start, BAR * 2, "and does not move (no ripple)");
    expectEq ((int) Lane (f.doc->getSong().findById (f.kitLane)).getClips().size(), 2, "the pattern track was cut too");

    f.doc->undoLast();
    expectEq (f.span (a).end, BAR * 4, "undo restores the clip");

    auto made = f.tl.duplicateRange ({ 0, BAR, { f.audioTrack } });
    expectEq (made.size(), 1, "duplicate range copies what is inside");
    expectEq (spanOf (Clip (f.tl.findClip (made[0])), f.map).start, BAR, "to right after the range");

    Fixture g;
    auto c = g.audioClip (g.audioLane, 1, 1);
    auto d = g.tl.duplicate ({ c });
    expectEq (g.span (d[0]).start, BAR * 2, "Ctrl+D puts the copy right after the clip");
    g.tl.nudge ({ c, d[0] }, Q);
    expectEq (g.span (c).start, BAR + Q, "period nudges by the snap value");
    g.tl.nudge ({ c, d[0] }, -BAR * 5);
    expectEq (g.span (c).start, BAR + Q, "a nudge that would go before 0 does nothing");
    g.tl.setMuted ({ c }, true);
    expect (g.clip (c).isMuted(), "Ctrl+M mutes the clip");
    g.tl.deleteClips ({ c });
    expect (! g.tl.findClip (c).isValid(), "Delete removes it");

    section ("Insert time and delete time (the only ripple edits)");
    Fixture h;
    auto x = h.audioClip (h.audioLane, 0, 2);
    auto y = h.audioClip (h.audioLane, 4, 2);
    auto q = h.tl.placeClip (h.kitLane, h.beat1, BAR * 4);
    auto marker = h.ed.addMarker (BAR * 4, "Hook");
    h.doc->getUndoManager().clearUndoHistory();
    h.tl.insertTime (BAR, BAR * 2);
    expectEq (h.countSteps(), 1, "insert time is one undo step");
    expectEq (h.span (x).end, BAR, "a clip across the insert point is cut there");
    expectEq (h.span (y).start, BAR * 6, "later clips move later");
    expectEq (h.span (q).start, BAR * 6, "on every track");
    expectEq ((juce::int64) h.doc->getSong().findById (marker)[P::tick], BAR * 6, "markers move too");
    h.tl.deleteTime (BAR, BAR * 3);
    expectEq (h.span (y).start, BAR * 4, "delete time closes the gap");
    expectEq ((juce::int64) h.doc->getSong().findById (marker)[P::tick], BAR * 4, "and markers follow");
    h.tl.deleteTime (BAR * 3, BAR * 5);
    expect (! h.doc->getSong().findById (marker).isValid(), "a marker inside deleted time goes");
}

void testClipboard()
{
    section ("Copy and paste");
    Fixture f;
    auto a = f.audioClip (f.audioLane, 1, 1);
    auto b = f.audioClip (f.audio2Lane, 2, 1);
    auto p = f.tl.placeClip (f.kitLane, f.beat1, BAR);
    auto cb = f.tl.copyToClipboard ({ a, b, p });
    expectEq ((int) cb.items.size(), 3, "three clips copied");
    f.doc->getUndoManager().clearUndoHistory();
    auto made = f.tl.paste (cb, f.audioTrack, BAR * 8);
    expectEq (made.size(), 3, "three clips pasted");
    expectEq (f.countSteps(), 1, "paste is one undo step");
    std::map<juce::String, juce::int64> starts;
    for (auto& id : made) starts[Clip (f.tl.findClip (id)).state.getParent().getParent()[P::id].toString()] = f.span (id).start;
    expectEq (starts[f.audioLane], BAR * 8, "audio lands at the playhead on the chosen track");
    expectEq (starts[f.audio2Lane], BAR * 9, "keeping its spacing to the next track");
    expectEq (starts[f.kitLane], BAR * 8, "the pattern clip goes back to its own track");
}

void testTransport()
{
    section ("Silent transport (until the engine is joined up)");
    auto doc = createNewSong();
    StubTransport t;
    double now = 1000.0;
    t.clock = [&] { return now; };
    t.setSong (doc.get());
    expect (! t.isPlaying(), "starts stopped");
    t.play();
    now += 500.0;
    expectEq (t.getPositionSamples(), (juce::int64) 24000, "half a second at 48 kHz");
    t.stop();
    now += 500.0;
    expectEq (t.getPositionSamples(), (juce::int64) 24000, "stops where it is");
    t.setPositionSamples (0);
    SongEditor (*doc).setLoop (0, BAR, true);
    const auto loopEnd = doc->getSong().getTempoMap().ticksToSamples (BAR);
    t.play();
    now += 1000.0 * (double) (loopEnd + 4800) / 48000.0;
    expectEq (t.getPositionSamples(), (juce::int64) 4800, "wraps inside the loop range");
    t.record();
    expect (t.isRecording(), "record runs the clock");
    expect (t.getStatusText().isNotEmpty(), "says it is not the real engine");
}
} // namespace

void runExportTests (int& checks, int& failures);
void runAutomationTests (int& checks, int& failures); // AutomationTests.cpp (Spec 18)
void runImportTests (int& checks, int& failures); // ImportTests.cpp (Spec 2 import)
void runRenderTests (int& checks, int& failures); // RenderTests.cpp (Spec 21)
void runInstrumentTests (int& checks, int& failures); // InstrumentTests.cpp (808, rolls)
void runTrackOrderTests (int& checks, int& failures); // TrackOrderTests.cpp (dragging headers)
void runTrackSizesTests (int& checks, int& failures); // TrackSizesTests.cpp (presets, take lane sizes)
void runWaveTests (int& checks, int& failures); // WaveTests.cpp (detailed waveforms)
void runEdgePanelTests (int& checks, int& failures); // EdgePanelTests.cpp (auto-hide browser)

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    testView();
    testTools();
    testPlaceAndMove();
    testCrossfades();
    testTrimSlipSplit();
    testRangeEdits();
    testClipGain();
    testClipboard();
    testTransport();
    runPatternTests (checks, failures);
    runMidiRecordTests (checks, failures);
    testMixer (checks, failures);
    runExportTests (checks, failures);
    runVocalTests (checks, failures);
    runImportTests (checks, failures);
    runAutomationTests (checks, failures);
    runRenderTests (checks, failures);
    runInstrumentTests (checks, failures);
    runWaveTests (checks, failures);
    runEdgePanelTests (checks, failures);
    runTrackOrderTests (checks, failures);
    runTrackSizesTests (checks, failures);
    std::printf ("\n%d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
