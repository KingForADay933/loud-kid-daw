// LKA Campus automation tests (Spec 18): writing modes through the AutomationWriter (Touch,
// Latch, Write, Read held, Keep last move, Suspend), one undo step per lane per pass, and
// "Automation follows edits". Headless, with the silent transport on a test clock. AGPLv3.
#include "AutomationEdits.h"
#include "AutomationWriter.h"
#include "NewSong.h"
#include "StubTransport.h"
#include "TimelineEdits.h"
#include <cstdio>

using namespace campus;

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

void expectNear (double a, double b, double tol, const juce::String& what)
{
    expect (std::abs (a - b) <= tol, what + " (got " + juce::String (a, 4) + ", wanted " + juce::String (b, 4) + ")");
}

constexpr juce::int64 Q = ticksPerQuarter;
constexpr juce::int64 BAR = Q * 4;

struct Rig
{
    std::unique_ptr<SongDocument> doc = createNewSong();
    StubTransport transport;
    double now = 1000.0;
    std::unique_ptr<AutomationWriter> writer;
    juce::String track;
    ParamRef fader;

    Rig()
    {
        transport.clock = [this] { return now; };
        transport.setSong (doc.get());
        SongEditor ed (*doc);
        ed.setPlayMode (PlayMode::song);
        track = doc->getSong().getTracks().front().getId();
        fader = { track, autom::ParamId::fader, {} };
        writer = std::make_unique<AutomationWriter> (*doc, transport);
        doc->getUndoManager().clearUndoHistory();
    }
    /** Run the clock and the writer's timer (30 a second). */
    void run (double ms)
    {
        for (double t = 0; t < ms; t += 33.0)
        {
            now += juce::jmin (33.0, ms - t);
            writer->tick();
        }
    }
    double msPerBar() const { return 4.0 * 60000.0 / doc->getSong().getTempoMap().getBpm(); }
    AutoLane lane() const { return doc->getSong().findTrack (track).findAutoLane (autom::ParamId::fader); }
    double laneAt (juce::int64 tick) const { return autom::valueAt (lane().read (autom::stripRange (autom::ParamId::fader)), (double) tick); }
    juce::String flatLane (double db, autom::Mode mode)
    {
        SongEditor ed (*doc);
        auto id = ed.addAutoLane (track, autom::ParamId::fader, {}, { { 0.0, db } });
        ed.setAutoMode (id, mode);
        doc->getUndoManager().clearUndoHistory();
        return id;
    }
    void play() { transport.setPositionSamples (0); transport.play(); writer->tick(); }
    void stop() { transport.stop(); writer->tick(); }
};

void testNoLane()
{
    std::printf ("Automation: controls without a lane\n");
    Rig r;
    expect (! r.writer->grab (r.fader, -6.0), "no lane: the control changes the song as usual");
    r.writer->release (r.fader);
    expect (! r.writer->isAutomated (r.fader), "not automated");
    expectNear (r.writer->displayValue (r.fader, -3.0), -3.0, 1e-9, "shows the song's own value");
}

void testRead()
{
    std::printf ("Automation: Read\n");
    Rig r;
    SongEditor ed (*r.doc);
    const auto id = ed.addAutoLane (r.track, autom::ParamId::fader, {}, { { 0.0, -10.0 }, { (double) BAR, -20.0 } });
    expect (r.writer->isAutomated (r.fader), "a Read lane with points plays");
    expectNear (r.writer->displayValue (r.fader, 0.0), -10.0, 0.01, "the fader shows the lane at the playhead");
    expect (r.writer->grab (r.fader, -3.0), "held in Read: automation takes it");
    expectNear (r.writer->displayValue (r.fader, 0.0), -3.0, 1e-9, "plays the held value");
    r.writer->release (r.fader);
    expectNear (r.writer->displayValue (r.fader, 0.0), -10.0, 0.01, "snaps back to the lane on release");
    const auto before = AutoLane (r.doc->getSong().findById (id)).getPoints().size();
    r.play();
    r.writer->grab (r.fader, -4.0);
    r.run (200);
    r.writer->move (r.fader, -5.0);
    r.writer->release (r.fader);
    r.stop();
    expect (AutoLane (r.doc->getSong().findById (id)).getPoints().size() == before, "Read writes nothing");
    expect (r.writer->hasLastMove (r.fader), "but the move is remembered for Keep last move");

    SongEditor (*r.doc).setAutomationSuspended (true);
    expect (! r.writer->isAutomated (r.fader), "Suspend: no lane plays");
    expect (! r.writer->grab (r.fader, -1.0), "Suspend: the control changes the song");
    r.writer->release (r.fader);
    SongEditor (*r.doc).setAutomationSuspended (false);
    SongEditor (*r.doc).setPlayMode (PlayMode::pattern);
    expect (! r.writer->isAutomated (r.fader), "Pattern mode: lanes do not play");
}

void testTouch()
{
    std::printf ("Automation: Touch\n");
    Rig r;
    r.flatLane (0.0, autom::Mode::touch);
    const double bar = r.msPerBar();
    r.play();
    r.run (bar);                       // bar 1 untouched
    expect (r.writer->grab (r.fader, -12.0), "Touch: grabbed");
    r.run (bar);                       // held through bar 2
    r.writer->move (r.fader, -12.0);
    r.writer->release (r.fader);       // glides back over 250 ms
    r.run (bar);
    r.stop();
    expectNear (r.laneAt (BAR / 2), 0.0, 0.01, "before the touch: the lane as it was");
    expectNear (r.laneAt (BAR + BAR / 2), -12.0, 0.6, "while held: the written value");
    expectNear (r.laneAt (BAR * 2 + BAR / 2), 0.0, 0.6, "after the glide: back on the lane");
    expect (r.doc->getUndoManager().canUndo(), "the pass is an undo step");
    r.doc->getUndoManager().undo();
    expectNear (r.laneAt (BAR + BAR / 2), 0.0, 0.01, "one undo takes the whole pass away");
    expect (! r.doc->getUndoManager().canUndo(), "one undo step per lane per pass");
}

void testLatch()
{
    std::printf ("Automation: Latch\n");
    Rig r;
    r.flatLane (0.0, autom::Mode::latch);
    const double bar = r.msPerBar();
    r.play();
    r.run (bar);
    r.writer->grab (r.fader, -6.0);
    r.run (100);
    r.writer->release (r.fader);
    expectNear (r.writer->displayValue (r.fader, 0.0), -6.0, 1e-9, "Latch: holds the value after release");
    r.run (bar * 2);
    r.stop();
    expectNear (r.laneAt (BAR * 2 + BAR / 2), -6.0, 0.6, "written until stop");
    expectNear (r.laneAt (BAR / 2), 0.0, 0.01, "nothing written before the first touch");
    const auto n = r.lane().getPoints().size();
    expect (n <= 6, "thinned: a held value is a few points, not one per tick (" + juce::String ((int) n) + ")");
    expect (r.lane().getMode() == autom::Mode::latch, "stays in Latch");
}

void testWrite()
{
    std::printf ("Automation: Write\n");
    Rig r;
    r.flatLane (-3.0, autom::Mode::write);
    const double bar = r.msPerBar();
    r.play();
    r.run (bar);
    r.writer->grab (r.fader, -9.0);
    r.run (bar);
    r.writer->release (r.fader);
    r.run (bar / 2);
    r.stop();
    expectNear (r.laneAt (BAR / 2), -3.0, 0.6, "Write: writes the lane's value from the start, untouched");
    expectNear (r.laneAt (BAR + BAR / 2), -9.0, 0.6, "then the moved value");
    expect (r.lane().getMode() == autom::Mode::latch, "drops to Latch after the pass");
    r.doc->getUndoManager().undo();
    expect (r.lane().getMode() == autom::Mode::write, "the same undo step puts Write back");
}

void testKeepLastMove()
{
    std::printf ("Automation: Keep last move\n");
    Rig r;
    expect (! r.writer->keepLastMove (r.fader), "nothing to keep yet");
    r.play();
    r.run (r.msPerBar());
    expect (! r.writer->grab (r.fader, -2.0), "no lane: normal move");
    r.writer->move (r.fader, -8.0);
    r.run (200);
    r.writer->move (r.fader, -8.0);
    r.writer->release (r.fader);
    r.stop();
    expect (r.writer->hasLastMove (r.fader), "remembered");
    expect (r.writer->getLastTouched() == r.fader, "last touched control (Ctrl+Alt+A)");
    expect (r.writer->keepLastMove (r.fader), "kept");
    expect (r.lane().isValid() && r.lane().hasData(), "made a lane with the move on it");
    expectNear (r.laneAt (BAR + Q / 2), -8.0, 0.6, "at the move's time");
    r.doc->getUndoManager().undo();
    expect (! r.lane().isValid(), "one undo takes the lane and move away");
}

void testFollowsEdits()
{
    std::printf ("Automation: follows edits\n");
    auto doc = createNewSong();
    SongEditor ed (*doc);
    TimelineEditor tl (*doc);
    const auto trackId = ed.addTrack (TrackType::audio, "Gtr");
    const auto laneId = tl.firstLaneOf (trackId);
    const auto map = doc->getSong().getTempoMap();
    const auto wav = ed.addAudioFile ({ "Audio/loop.wav", "abc", 1, map.ticksToSamples (BAR * 8) });
    const auto clip = tl.placeClip (laneId, wav, 0);
    tl.trimEnd (clip, BAR);
    const auto lane = ed.addAutoLane (trackId, autom::ParamId::fader, {}, { { 0.0, -6.0 }, { (double) BAR - 1, -6.0 }, { (double) BAR, 0.0 } });
    auto read = [&] (juce::int64 t)
    {
        return autom::valueAt (AutoLane (doc->getSong().findById (lane)).read (autom::stripRange (autom::ParamId::fader)), (double) t);
    };
    expect (doc->getSong().automationFollowsEdits(), "on by default");
    tl.moveClips ({ { clip, BAR * 2, {} } });
    expectNear (read (BAR * 2 + BAR / 2), -6.0, 0.01, "moving a clip takes its automation along");
    expect (read (BAR / 2) > -5.0, "and leaves its old place (the line goes straight across)");
    doc->getUndoManager().undo();
    expectNear (read (BAR / 2), -6.0, 0.01, "one undo puts both back");

    ed.setAutomationFollowsEdits (false);
    tl.moveClips ({ { clip, BAR * 4, {} } });
    expectNear (read (BAR / 2), -6.0, 0.01, "switched off: automation stays put");
    ed.setAutomationFollowsEdits (true);

    tl.insertTime (0, BAR);
    expectNear (read (BAR + BAR / 2), -6.0, 0.01, "Insert time pushes every lane later");
}
} // namespace

void runAutomationTests (int& checks, int& failures)
{
    gChecks = &checks;
    gFailures = &failures;
    testNoLane();
    testRead();
    testTouch();
    testLatch();
    testWrite();
    testKeepLastMove();
    testFollowsEdits();
}
