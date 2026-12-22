// LKA Campus: MIDI keyboard recording tests (Spec 16). AGPLv3.
// Run from CampusTimelineTests' main().
#include "MidiRecord.h"
#include "MidiCapture.h"
#include "NewSong.h"
#include <cstdio>

using namespace campus;
using namespace campus::patterns;

namespace
{
int mfailures = 0, mchecks = 0;
void check (bool ok, const juce::String& what)
{
    ++mchecks;
    if (! ok) { ++mfailures; std::printf ("  [FAIL] %s\n", what.toRawUTF8()); }
}

juce::MidiMessage on (int n, int v = 100) { return juce::MidiMessage::noteOn (1, n, (juce::uint8) v); }
juce::MidiMessage off (int n) { return juce::MidiMessage::noteOff (1, n); }

void testAssembler()
{
    std::printf ("MIDI recording: notes, sustain pedal, re-strikes (Spec 16)\n");
    NoteAssembler a;
    a.noteOn (0, 60, 90, "r");
    a.noteOff (480, 60);
    a.pedal (500, true);
    a.noteOn (600, 64, 80, "r");
    a.noteOff (700, 64);
    a.noteOn (800, 64, 70, "r");   // struck again while the pedal holds the first
    a.noteOff (900, 64);
    a.pedal (1200, false);
    auto n = a.takeAll (2000);
    check (n.size() == 3 && n[0].end == 480 && n[0].velocity == 90, "a plain note keeps its length and velocity");
    check (n.size() == 3 && n[1].start == 600 && n[1].end == 800, "a re-struck pedalled note ends where it is struck again");
    check (n.size() == 3 && n[2].end == 1200, "the pedal holds a note until it comes up");
    a.noteOn (0, 60, 100, "r");
    auto cut = a.takeStartedBefore (100);
    check (cut.size() == 1 && cut[0].end == 100, "a held note is cut at the boundary");
    a.noteOff (300, 60);
    check (a.takeAll (400).empty() && a.empty(), "and never comes back");
}

struct KitSong
{
    std::unique_ptr<SongDocument> doc = createNewSong();
    Track kit;
    Pattern beat;
    juce::String keys, kickRow;
    KitSong()
    {
        auto s = doc->getSong();
        kit = s.getTracks().front();
        beat = s.getPatterns().front();
        SongEditor (*doc).setPatternBars (beat.getId(), 1);   // these tests count in one-bar loops
        keys = kit.getRows()[7].getId();
        for (auto& r : kit.getRows()) if (r.getKind() == RowKind::hit && r.getTarget().equalsIgnoreCase ("A1")) kickRow = r.getId();
    }
    Pattern pat() const { return doc->getSong().findPattern (beat.getId()); }
    std::vector<RowNote> notesOn (const juce::String& row) const { return rowNotes (pat(), row); }
};

void testPatternMode()
{
    std::printf ("MIDI recording: Pattern mode overdubs, one undo per cycle, loop wrap (Spec 16)\n");
    KitSong k;
    const auto len = k.pat().getLengthTicks();
    const auto before = k.notesOn (k.keys).size();
    auto s = MidiRecordSession::forPattern (*k.doc, k.kit.getId(), k.beat.getId(), {});
    s->add (on (60), 100, k.keys);
    s->add (off (60), 500, k.keys);
    s->advance (len - 800);
    check (s->cyclesCommitted() == 0, "nothing lands before the cycle ends");
    s->advance (200);   // the transport looped back
    check (s->cyclesCommitted() == 1 && k.notesOn (k.keys).size() == before + 1, "the first cycle lands as the loop comes round");
    bool found = false;
    for (auto& rn : k.notesOn (k.keys)) found = found || (rn.data.tick == 100 && rn.data.length == 400 && rn.data.note == 60);
    check (found, "the note is where it was played, as long as it was held");
    s->add (on (62), len - 140, k.keys);   // held over the loop point
    s->advance (200);
    s->add (off (62), 300, k.keys);
    found = false;
    for (auto& rn : k.notesOn (k.keys)) found = found || (rn.data.note == 62 && rn.data.tick == len - 140 && rn.data.length == 140);
    check (s->cyclesCommitted() == 2 && found, "a note held over the loop point is cut at the end");
    s->add (on (64), 400, k.keys);
    s->add (off (64), 600, k.keys);
    check (s->finish (900).contains ("3 notes"), "stop commits the last cycle");
    check (k.notesOn (k.keys).size() == before + 3, "three notes overdubbed");
    k.doc->undoLast();
    check (k.notesOn (k.keys).size() == before + 2, "Ctrl+Z takes off only the last cycle");

    // Drum pads: keys on pad notes go to their hit rows; a pad with no row gets one.
    const auto kicks = k.notesOn (k.kickRow).size();
    auto d = MidiRecordSession::forPattern (*k.doc, k.kit.getId(), k.beat.getId(), {});
    d->add (on (36), 10, {});
    d->add (off (36), 50, {});
    d->add (on (99), 20, {});
    d->add (off (99), 60, {});
    d->finish (100);
    check (k.notesOn (k.kickRow).size() == kicks + 1, "key 36 lands on the A1 kick row");
    bool newRow = false;
    for (auto& r : k.doc->getSong().findTrack (k.kit.getId()).getRows())
        if (r.getKind() == RowKind::hit && r.getTarget() == "D16") newRow = k.notesOn (r.getId()).size() == 1;
    check (newRow, "a pad with no row gets a new hit row");

    // Count-in: a pickup in its last beat lands on the downbeat; earlier notes are dropped.
    KitSong c;
    const auto cBefore = c.notesOn (c.keys).size();
    auto ci = MidiRecordSession::forPattern (*c.doc, c.kit.getId(), c.beat.getId(), {});
    ci->add (on (70), -2000, c.keys);
    ci->add (off (70), -1800, c.keys);
    ci->add (on (72), -200, c.keys);
    ci->add (off (72), 200, c.keys);
    ci->finish (1000);
    auto cn = c.notesOn (c.keys);
    check (cn.size() == cBefore + 1, "only the late pickup is kept");
    found = false;
    for (auto& rn : cn) found = found || (rn.data.note == 72 && rn.data.tick == 0);
    check (found, "the pickup is on the downbeat");

    // Replace: a cycle clears the rows it plays on first.
    KitSong r;
    SongEditor (*r.doc).addNotes (r.beat.getId(), { { r.keys, 0, 240, 100, 48, false }, { r.keys, 960, 240, 100, 50, false } });
    MidiRecordSession::Options rep;
    rep.replace = true;
    auto rs = MidiRecordSession::forPattern (*r.doc, r.kit.getId(), r.beat.getId(), rep);
    rs->add (on (67), 480, r.keys);
    rs->add (off (67), 700, r.keys);
    rs->finish (800);
    check (r.notesOn (r.keys).size() == 1 && r.notesOn (r.keys)[0].data.note == 67, "Replace clears the row");

    // Quantize as I play, and discard.
    KitSong q;
    const auto qBefore = q.notesOn (q.keys).size();
    MidiRecordSession::Options qo;
    qo.quantize = true;
    auto qs = MidiRecordSession::forPattern (*q.doc, q.kit.getId(), q.beat.getId(), qo);
    qs->add (on (60), 250, q.keys);
    qs->add (off (60), 470, q.keys);
    qs->finish (600);
    found = false;
    for (auto& rn : q.notesOn (q.keys)) found = found || (rn.data.note == 60 && rn.data.tick == 240 && rn.data.length == 220);
    check (found, "Quantize as I play moves the start to the snap and keeps the length");
    auto ds = MidiRecordSession::forPattern (*q.doc, q.kit.getId(), q.beat.getId(), {});
    ds->add (on (61), 0, q.keys);
    ds->add (off (61), 100, q.keys);
    ds->advance (q.pat().getLengthTicks() - 800);
    ds->advance (200);
    ds->add (on (63), 0, q.keys);
    ds->discard();
    check (q.notesOn (q.keys).size() == qBefore + 1, "Ctrl+Period takes off the whole pass");
}

void testSongMode()
{
    std::printf ("MIDI recording: Song mode makes new patterns, 16 bars each (Spec 16)\n");
    check (songChunks (3840 * 2 + 100, 3840 * 20 + 5, 3840) == std::vector<std::pair<juce::int64, int>> { { 7680, 16 }, { 7680 + 16 * 3840, 3 } },
           "bar-aligned 16-bar chunks");
    KitSong k;
    const auto patternsBefore = k.doc->getSong().getPatterns().size();
    auto s = MidiRecordSession::forSong (*k.doc, k.kit.getId(), 3840 * 2, std::nullopt, {});
    s->add (on (60), 3840 * 2 + 10, k.keys);
    s->add (off (60), 3840 * 2 + 500, k.keys);
    s->add (on (64), 3840 * 19, k.keys);
    s->add (off (64), 3840 * 19 + 960, k.keys);
    const auto msg = s->finish (3840 * 20);
    auto song = k.doc->getSong();
    check (song.getPatterns().size() == patternsBefore + 2 && msg.contains ("2 new patterns"), "a 18-bar pass becomes two patterns");
    Pattern first, second;
    for (auto& p : song.getPatterns())
    {
        if (p.getName() == k.kit.getName() + " rec 1") first = p;
        if (p.getName() == k.kit.getName() + " rec 2") second = p;
    }
    check (first.isValid() && first.getLengthTicks() == 16 * 3840 && second.isValid() && second.getLengthTicks() == 2 * 3840, "16 bars, then the rest");
    check (first.isValid() && rowNotes (first, k.keys).size() == 1 && rowNotes (first, k.keys)[0].data.tick == 10, "notes are placed inside their pattern");
    int clips = 0;
    for (auto& lane : song.findTrack (k.kit.getId()).getLanes())
        for (auto& c : lane.getClips())
            if (c.getSource() == first.getId() && c.getStart() == 3840 * 2) ++clips;
    check (clips == 1, "a clip of the new pattern where the pass was played");
    k.doc->undoLast();
    check (k.doc->getSong().getPatterns().size() == patternsBefore, "a Song mode pass is one undo step");

    {
        KitSong pre;
        auto ps = MidiRecordSession::forSong (*pre.doc, pre.kit.getId(), 3840 * 2, std::nullopt, {});
        ps->add (on (60), 3840, pre.keys);               // a bar early: played along with the pre-roll
        ps->add (off (60), 3840 + 100, pre.keys);
        ps->add (on (62), 3840 * 2 - 40, pre.keys);      // just early: meant for the first beat
        ps->add (off (62), 3840 * 2 + 400, pre.keys);
        ps->finish (3840 * 3);
        Pattern got;
        for (auto& pp : pre.doc->getSong().getPatterns()) if (pp.getName().contains (" rec ")) got = pp;
        check (got.isValid() && got.getLengthTicks() == 3840 && rowNotes (got, pre.keys).size() == 1 && rowNotes (got, pre.keys)[0].data.tick == 0,
               "pre-roll from the playhead: notes played along with it are dropped, a late pickup lands on the first beat");
    }

    KitSong r;
    auto rs = MidiRecordSession::forSong (*r.doc, r.kit.getId(), 0, std::make_pair<juce::int64, juce::int64> (3840 * 4, 3840 * 6), {});
    rs->add (on (60), 3840 * 3, r.keys);
    rs->add (off (60), 3840 * 3 + 100, r.keys);
    rs->add (on (62), 3840 * 5, r.keys);
    rs->add (off (62), 3840 * 7, r.keys);
    rs->finish (3840 * 8);
    Pattern p;
    for (auto& pp : r.doc->getSong().getPatterns()) if (pp.getName().contains (" rec ")) p = pp;
    check (p.isValid() && p.getLengthTicks() == 2 * 3840 && rowNotes (p, r.keys).size() == 1 && rowNotes (p, r.keys)[0].data.length == 3840,
           "a selection keeps only what is inside it, cut at its end");
}

void testCapture()
{
    std::printf ("MIDI capture: notes played without pressing record (Spec 19)\n");
    auto ev = [] (juce::MidiMessage m, double ms, bool playing = false, juce::int64 sample = 0)
    { return TimedMidi { m, sample, ms, playing }; };

    std::vector<TimedMidi> h { ev (on (60), 0), ev (off (60), 200), ev (on (62), 3000), ev (off (62), 3300) };
    auto ph = lastPhrase (h);
    check (ph.size() == 2 && ph[0].message.getNoteNumber() == 62, "2.8 s with nothing sounding ends a phrase");
    std::vector<TimedMidi> pedal { ev (on (60), 0), ev (juce::MidiMessage::controllerEvent (1, 64, 127), 100), ev (off (60), 200),
                                   ev (juce::MidiMessage::controllerEvent (1, 64, 0), 2900), ev (on (62), 3000), ev (off (62), 3300) };
    check (lastPhrase (pedal).size() == pedal.size(), "a held pedal keeps the phrase going");
    check (lastPhrase ({ ev (juce::MidiMessage::controllerEvent (1, 1, 20), 5) }).empty(), "no notes, no phrase");
    std::vector<TimedMidi> mixed { ev (on (60), 100, false), ev (off (60), 150, false), ev (on (61), 1000, true), ev (off (61), 1100, true) };
    check (playedSince (mixed, 900).size() == 2 && playedSince (mixed, 1050).size() == 1, "played since play started: only while playing, from then on");

    // Stopped: a pattern at the song's tempo (140 BPM: a beat is 428.57 ms), first note on beat 1.
    KitSong k;
    const auto before = k.doc->getSong().getPatterns().size();
    const double beat = 60000.0 / 140.0;
    std::vector<TimedMidi> phrase { ev (on (60), 5000), ev (off (60), 5000 + beat), ev (on (64, 90), 5000 + 4 * beat), ev (off (64), 5000 + 5 * beat),
                                    ev (on (67), 5000 + 40 * beat), ev (off (67), 5000 + 41 * beat) };
    auto r = capturePhrase (*k.doc, k.kit.getId(), phrase, k.keys);
    auto song = k.doc->getSong();
    check (r.ok && song.getPatterns().size() == before + 1, "a new pattern: " + r.message);
    auto p = song.findPattern (r.patternId);
    const auto notes = rowNotes (p, k.keys);
    check (p.isValid() && p.getLengthTicks() == 8 * 3840, "sized to whole bars, at most 8 (the note in bar 11 is left out)");
    check (notes.size() == 2 && notes[0].data.tick == 0 && notes[0].data.length == 960 && notes[1].data.tick == 3840 && notes[1].data.velocity == 90,
           "first note on beat 1, the next a bar later, lengths and velocity as played");
    k.doc->undoLast();
    check (k.doc->getSong().getPatterns().size() == before, "one undo step takes it all off");
    std::vector<TimedMidi> shortPhrase { ev (on (60), 0), ev (off (60), beat / 2) };
    auto r2 = capturePhrase (*k.doc, k.kit.getId(), shortPhrase, k.keys);
    check (r2.ok && k.doc->getSong().findPattern (r2.patternId).getLengthTicks() == 3840, "a short phrase makes a 1-bar pattern");

    // Playing, Pattern mode: into the current pattern, as a Spec 16 pass would have.
    KitSong pm;
    const auto map = pm.doc->getSong().getTempoMap();
    const auto was = pm.notesOn (pm.keys).size();
    std::vector<TimedMidi> played { ev (on (60), 1000, true, map.ticksToSamples (100)), ev (off (60), 1100, true, map.ticksToSamples (500)) };
    auto r3 = capturePlayed (*pm.doc, pm.kit.getId(), played, true, pm.beat.getId(), 0, 600, pm.keys);
    check (r3.ok && pm.notesOn (pm.keys).size() == was + 1 && r3.patternId == pm.beat.getId(), "Pattern mode: the notes land in the pattern");
    pm.doc->undoLast();
    check (pm.notesOn (pm.keys).size() == was, "one undo step");

    // Playing, Song mode: new patterns over what was played.
    KitSong sm;
    const auto pats = sm.doc->getSong().getPatterns().size();
    std::vector<TimedMidi> songPlayed { ev (on (60), 1000, true, map.ticksToSamples (7680 + 10)), ev (off (60), 1100, true, map.ticksToSamples (7680 + 500)) };
    auto r4 = capturePlayed (*sm.doc, sm.kit.getId(), songPlayed, false, {}, 7680, 7680 + 960, sm.keys);
    check (r4.ok && sm.doc->getSong().getPatterns().size() == pats + 1, "Song mode: a new pattern clip where it was played");
    check (! capturePlayed (*sm.doc, sm.kit.getId(), {}, false, {}, 0, 100, sm.keys).ok, "nothing played: nothing captured");
}
} // namespace

int runMidiRecordTests (int& checks, int& failures)
{
    testAssembler();
    testPatternMode();
    testSongMode();
    testCapture();
    checks += mchecks;
    failures += mfailures;
    return mfailures;
}
