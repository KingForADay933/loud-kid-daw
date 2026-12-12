// LKA Campus step grid and piano roll logic tests (Specs 6 and 13). AGPLv3.
// Run from CampusTimelineTests' main().
#include "NewSong.h"
#include "PatternLogic.h"
#include <cstdio>

using namespace campus;
using namespace campus::patterns;

namespace
{
int pfailures = 0, pchecks = 0;

void check (bool ok, const juce::String& what)
{
    ++pchecks;
    if (! ok)
    {
        ++pfailures;
        std::printf ("  [FAIL] %s\n", what.toRawUTF8());
    }
}

void testKeys()
{
    std::printf ("Keep in key: scales, snapping, scale steps, names (Spec 13)\n");
    const SongKey cMajor { 0, false }, cMinor { 0, true }, aMinor { 9, true };
    check (inKey (60, cMajor) && ! inKey (61, cMajor) && inKey (63, cMinor) && ! inKey (64, cMinor), "C major has E, C minor has Eb");
    check (snapUpInKey (61, cMajor) == 62 && snapUpInKey (66, cMajor) == 67 && snapUpInKey (60, cMajor) == 60, "out-of-key notes go up to the next in-key note");
    check (stepInKey (60, 1, cMajor) == 62 && stepInKey (64, 1, cMajor) == 65 && stepInKey (60, -1, cMajor) == 59, "one scale step up and down");
    check (stepInKey (60, 7, cMajor) == 72 && stepInKey (60, 2, cMinor) == 63, "seven steps is an octave; C minor's third is Eb");
    check (stepInKey (61, 1, cMajor) == 62 && stepInKey (61, -1, cMajor) == 60, "an out-of-key note lands on the scale first");
    check (stepInKey (127, 3, cMajor) == 127 && stepInKey (0, -2, cMajor) == 0, "clamped at the ends");
    check (inKey (69, aMinor) && inKey (67, aMinor) && ! inKey (68, aMinor), "A minor is all naturals");
    check (noteName (60) == "C4" && noteName (36) == "C2" && noteName (63) == "D#4", "note names (60 = C4)");
    auto picker = pickerNotes (60, cMajor);
    check (picker.size() == 25 && picker[0] == 48 && inKey (picker[14], cMajor) && ! inKey (picker[15], cMajor), "picker lists the scale first");

    auto doc = createNewSong();
    check (SongKey::of (doc->getSong()).name() == "C major", "new songs are in C major");
    SongEditor (*doc).setKey ("D#", "minor");
    auto k = SongKey::of (doc->getSong());
    check (k.root == 3 && k.minor, "D# minor parses");
}

void testCells()
{
    std::printf ("Grid cells: chords, off-step notches, held notes (Specs 6, 13)\n");
    auto doc = createNewSong();
    SongEditor ed (*doc);
    auto s = doc->getSong();
    auto kit = s.getTracks().front();
    const auto beat = s.getPatterns().front().getId();
    const auto keys = kit.getRows()[7].getId();
    const auto kick = kit.getRows()[0].getId();

    check (rowIsEmpty (s.findPattern (beat), keys), "a new row is empty (drawn dimmed)");
    ed.addNotes (beat, { { keys, 0, 960, 90, 60, false }, { keys, 0, 960, 80, 67, false }, { keys, 0, 960, 70, 64, false },
                         { keys, 1000, 100, 100, 62, false } });
    ed.setStep (beat, kick, 3, true, 110);
    auto cells = rowCells (s.findPattern (beat), keys);
    check (cells.size() == 16, "16 steps in a 1-bar 1/16 pattern");
    check (cells[0].on && cells[0].note == 67 && cells[0].extra == 2 && cells[0].velocity == 80, "a chord shows its top note and +2");
    check (cells[1].held && cells[3].held && ! cells[1].on, "a 1/4 note holds over the next three steps");
    // Tick 1000 is inside step 5 (960 to 1199) but not on it: the step shows a notch.
    check (cells[4].on && cells[4].offStep && cells[4].note == 62 && ! cells[4].held, "an off-step note shows a notch on its step");
    check (! cells[5].on && ! cells[0].offStep, "no notch on whole steps");
    auto kc = rowCells (s.findPattern (beat), kick);
    check (kc[3].on && kc[3].velocity == 110 && kc[3].note == -1, "hit row step with its velocity and no pitch");

    ed.setStep (beat, keys, 0, false);
    check (! rowCells (s.findPattern (beat), keys)[0].on, "step off removes the whole chord");

    ed.setPatternStepTicks (beat, 160);
    check (stepCount (s.findPattern (beat)) == 24, "1/16 triplets: 24 steps a bar");
}

void testPianoRollEdits()
{
    std::printf ("Piano roll edits: transpose, nudge, quantize, duplicate, drag (Spec 13)\n");
    auto doc = createNewSong();
    SongEditor ed (*doc);
    auto s = doc->getSong();
    auto kit = s.getTracks().front();
    const auto beat = s.getPatterns().front().getId();
    const auto keys = kit.getRows()[7].getId();
    const SongKey cMajor { 0, false };
    auto pat = [&] { return s.findPattern (beat); };
    auto at = [&] (int i) { return NoteData::from (pat().getNotes()[(size_t) i]); };

    auto idx = ed.addNotes (beat, { { keys, 0, 480, 100, 60, false }, { keys, 0, 480, 100, 64, false }, { keys, 0, 480, 100, 67, false } });
    idx = transpose (ed, pat(), idx, 1, true, cMajor);
    check (at (idx[0]).note == 62 && at (idx[1]).note == 65 && at (idx[2]).note == 69, "C triad up one scale step = D minor (D F A)");
    doc->undoLast();
    check (at (idx[0]).note == 60, "one undo step");
    idx = transpose (ed, pat(), idx, 1, false, cMajor);
    check (at (idx[0]).note == 61 && at (idx[1]).note == 65, "keep in key off: semitones");
    doc->undoLast();
    idx = shiftOctave (ed, pat(), idx, -1);
    check (at (idx[0]).note == 48 && at (idx[2]).note == 55, "octave down");

    idx = nudge (ed, pat(), idx, 240);
    check (at (idx[0]).tick == 240, "nudge right by the snap");
    idx = nudge (ed, pat(), idx, -10000);
    check (at (idx[0]).tick == 0, "nudge stops at the pattern start");
    idx = nudge (ed, pat(), idx, 100000);
    check (at (idx[0]).tick == 3840 - 480, "and at the pattern end");

    auto off = ed.addNotes (beat, { { keys, 250, 200, 100, 72, false } });
    auto q = quantize (ed, pat(), keys, off, 240);
    check (at (q[0]).tick == 240, "Q snaps a start to the nearest grid line");
    check (roundToGrid (359, 240) == 240 && roundToGrid (360, 240) == 480 && floorToGrid (479, 240) == 240, "grid rounding");

    auto copies = duplicateAfter (ed, pat(), q);
    check (copies.size() == 1 && at (copies[0]).tick == 440 && at (copies[0]).note == 72, "Ctrl+D puts a copy right after");

    auto moved = moveBy (ed, pat(), copies, 480, 1, true, cMajor, false);
    check (at (moved[0]).tick == 920 && at (moved[0]).note == 74, "drag up a semitone with keep in key lands on D (in key, above C#)");
    auto copied = moveBy (ed, pat(), moved, 960, 0, true, cMajor, true);
    check (at (copied[0]).tick == 1880 && pat().getNotes().size() == 6, "Shift-drag copies");
    auto out = ed.addNotes (beat, { { keys, 2400, 240, 100, 61, false } });
    auto still = moveBy (ed, pat(), out, 240, 0, true, cMajor, false);
    check (at (still[0]).note == 61, "a time-only move never pulls an out-of-key note into key");

    auto rn = rowNotes (pat(), keys);
    check (rn.size() == pat().getNotes().size(), "every note is on the keys row");
}
} // namespace

int runPatternTests (int& checks, int& failures)
{
    testKeys();
    testCells();
    testPianoRollEdits();
    checks += pchecks;
    failures += pfailures;
    return pfailures;
}
