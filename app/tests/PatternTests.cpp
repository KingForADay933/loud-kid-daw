// LKA Campus step grid and piano roll logic tests (Specs 6 and 13). AGPLv3.
// Run from CampusTimelineTests' main().
#include "NewSong.h"
#include "ChordLogic.h"
#include "PatternLogic.h"
#include <algorithm>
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
    const SongKey cMajor { 0, Scale::major }, cMinor { 0, Scale::minor }, aMinor { 9, Scale::minor };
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
    check (k.root == 3 && k.scale == Scale::minor, "D# minor parses");
}

void testCells()
{
    std::printf ("Grid cells: chords, off-step notches, held notes (Specs 6, 13)\n");
    auto doc = createNewSong();
    SongEditor ed (*doc);
    auto s = doc->getSong();
    auto kit = s.getTracks().front();
    const auto beat = s.getPatterns().front().getId();
    ed.setPatternBars (beat, 1);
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
    ed.setPatternBars (beat, 1);
    const auto keys = kit.getRows()[7].getId();
    const SongKey cMajor { 0, Scale::major };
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
void testNotesAt()
{
    std::printf ("Alt+click: the notes in line with the pointer (Spec 13)\n");
    auto doc = createNewSong();
    SongEditor ed (*doc);
    auto s = doc->getSong();
    const auto kit = s.getTracks().front();
    const auto beat = s.getPatterns().front().getId();
    const auto keys = kit.getRows()[7].getId(), other = kit.getRows()[6].getId();
    NoteData muted { keys, 0, 960, 100, 70, false };
    muted.muted = true;
    ed.addNotes (beat, { { keys, 0, 960, 90, 60, false }, { keys, 240, 960, 100, 64, false }, { keys, 960, 480, 100, 67, false },
                         { keys, 480, 960, 50, 60, false }, muted, { other, 0, 960, 100, 72, false } });
    auto at = [&] (juce::int64 tick)
    {
        std::vector<std::pair<int, int>> out;   // note, velocity
        for (auto& rn : notesAt (s.findPattern (beat), keys, tick)) out.push_back ({ rn.data.note, rn.data.velocity });
        std::sort (out.begin(), out.end());
        return out;
    };
    using V = std::vector<std::pair<int, int>>;
    check (at (0) == V { { 60, 90 } }, "a note sounds from its start; muted notes and other rows don't");
    check (at (239) == V { { 60, 90 } } && at (240) == V { { 60, 90 }, { 64, 100 } }, "every note crossing the pointer, at its own velocity");
    check (at (480) == V { { 60, 50 }, { 64, 100 } }, "one pitch twice: the later note wins");
    check (at (1200) == V { { 60, 50 }, { 67, 100 } }, "a note is over at its end");
    check (at (1440).empty() && at (-1).empty() && at (3840).empty(), "nothing in a gap or outside the pattern");
}

void testScales()
{
    std::printf ("Scales: the nine scales, key names, parents, spelling (Spec 15)\n");
    check (scales().size() == 9, "nine scales");
    const SongKey cHarm { 0, Scale::harmonicMinor }, dDorian { 2, Scale::dorian }, cBlues { 0, Scale::blues };
    check (inKey (71, cHarm) && ! inKey (70, cHarm) && inKey (68, cHarm), "C harmonic minor has B and Ab");
    check (inKey (71, dDorian) && ! inKey (70, dDorian), "D dorian has B natural");
    check (inKey (66, cBlues) && ! inKey (62, cBlues) && cBlues.steps().size() == 6, "C blues has F#, no D");
    check (stepInKey (60, 5, { 0, Scale::majorPentatonic }) == 72, "five pentatonic steps is an octave");
    check (SongKey { 6, Scale::majorPentatonic }.name() == "F# major pentatonic", "scale names");
    check (cBlues.chordKey().scale == Scale::minor && SongKey { 0, Scale::majorPentatonic }.chordKey().scale == Scale::major, "parents");
    check (SongKey { 0, Scale::minor }.prefersFlats() && ! SongKey { 9, Scale::minor }.prefersFlats()
           && SongKey { 5, Scale::major }.prefersFlats() && ! SongKey { 7, Scale::mixolydian }.prefersFlats(), "flat keys");
    check (scaleFromId ("Harmonic Minor") == Scale::harmonicMinor && scaleFromId ("lydian") == Scale::major, "ids read back; unknown is major");

    auto doc = createNewSong();
    SongEditor (*doc).setKey ("A", "minor pentatonic");
    check (SongKey::of (doc->getSong()) .scale == Scale::minorPentatonic, "the song file holds the new scales");
}

void testChords()
{
    std::printf ("Chord stamp: root, inversions, Auto and fixed quality, names (Spec 15)\n");
    const SongKey cMajor { 0, Scale::major }, cMinor { 0, Scale::minor }, cHarm { 0, Scale::harmonicMinor };
    ChordSettings triad, inv1;
    inv1.inversion = 1;
    auto c = buildChord (62, inv1, cMajor);
    check (c.notes == std::vector<int> { 65, 69, 74 }, "spec example: C major, D4, 1st inversion = F4 A4 D5");
    check (c.quality == Quality::min && c.name() == "Dm / F" && c.readout() == "Dm / F (1st inversion)", "named Dm / F");
    c = buildChord (60, triad, cMajor);
    check (c.notes == std::vector<int> { 60, 64, 67 } && c.name() == "C", "C major triad");
    ChordSettings seventh;
    seventh.setSize (4);
    check (buildChord (71, seventh, cMajor).name() == "Bm7b5", "vii of C major is m7b5");
    check (buildChord (67, seventh, cMajor).notes == std::vector<int> { 67, 71, 74, 77 }, "G7 in C");
    check (buildChord (67, seventh, cHarm).quality == Quality::dom7 && buildChord (60, seventh, cHarm).quality == Quality::minMaj7, "harmonic minor: V7, i mMaj7");
    check (buildChord (63, seventh, cHarm).name() == "Eb+maj7", "harmonic minor III is +maj7, spelled with flats");
    seventh.inversion = 3;
    auto f = buildChord (65, seventh, cMinor);
    check (f.notes == std::vector<int> { 75, 77, 80, 84 } && f.name() == "Fm7 / Eb", "3rd inversion: the 7th is in the bass");
    ChordSettings fm1;
    fm1.inversion = 1;
    check (buildChord (65, fm1, cMinor).name() == "Fm / Ab", "spec example: Fm / Ab");
    fm1.setSize (4);
    check (buildChord (65, fm1, cMinor).readout() == "Fm7 / Ab (1st inversion)", "spec toolbar readout");

    ChordSettings fixed;
    fixed.setQuality (Quality::maj);
    check (buildChord (62, fixed, cMajor).notes == std::vector<int> { 62, 66, 69 }, "a fixed quality draws exactly that (D major in C)");
    fixed.setSize (4);
    check (! fixed.quality().has_value(), "7ths keep their own quality (Auto)");
    auto oop = buildChord (61, triad, cMajor);
    check (oop.outOfKeyRoot && oop.quality == Quality::min && oop.notes.front() == 61, "out-of-key root: next in-key shape (D's), on the clicked root");
    auto pent = buildChord (69, triad, { 9, Scale::minorPentatonic });
    check (pent.fromParent && pent.name() == "Am" && pent.readout().contains ("from A minor"), "pentatonic keys use the parent scale and say so");
    check (buildChord (127, triad, cMajor).notes.back() <= 127, "kept on the keyboard");

    ChordSettings s;
    s.setSize (4); s.inversion = 3; s.setSize (3);
    check (s.inversion == 2, "a 3rd inversion becomes 2nd on a triad");
    s.cycleInversion();
    check (s.inversion == 0, "I cycles back to root");

    check (recogniseChord ({ 60, 64, 67, 72 }, false)->name == "C", "octave doubles still name the chord");
    check (recogniseChord ({ 64, 67, 72 }, false)->name == "C / E" && recogniseChord ({ 64, 67, 72 }, false)->inversion == 1, "inversions recognised");
    check (! recogniseChord ({ 60, 62, 64 }, false).has_value() && ! recogniseChord ({ 60, 67 }, false).has_value(), "clusters and 5ths are not chords");
    check (recogniseChord ({ 57, 60, 64, 67 }, false)->name == "Am7", "Am7 (not C6)");

    auto doc = createNewSong();
    SongEditor ed (*doc);
    auto song = doc->getSong();
    const auto beat = song.getPatterns().front().getId();
    const auto keys = song.getTracks().front().getRows()[7].getId();
    ed.addNotes (beat, { { keys, 0, 960, 100, 65, false }, { keys, 0, 960, 100, 69, false }, { keys, 0, 960, 100, 74, false },
                         { keys, 960, 960, 100, 60, false }, { keys, 960, 960, 100, 62, false } });
    auto found = findChords (song.findPattern (beat), keys, cMajor);
    check (found.size() == 1 && found[0].tick == 0 && found[0].name == "Dm / F" && found[0].length == 960, "ruler names the chord group, not the cluster");
}

void testGhostsAndFold()
{
    std::printf ("Ghost notes and fold (Spec 15)\n");
    auto doc = createNewSong();
    SongEditor ed (*doc);
    auto song = doc->getSong();
    auto kit = song.getTracks().front();
    const auto beat = song.getPatterns().front().getId();
    const auto keys = kit.getRows()[7].getId();
    const auto bass = ed.addRow (kit.getId(), "Bass", RowKind::note, "", 36);
    ed.addNotes (beat, { { keys, 0, 960, 100, 64, false }, { bass, 0, 960, 100, 40, false } });
    auto p = song.findPattern (beat);
    auto others = otherNoteRows (song, p, keys);
    bool hasBass = false, hasSelf = false;
    for (auto& r : others) { hasBass = hasBass || r.rowId == bass; hasSelf = hasSelf || r.rowId == keys; }
    check (hasBass && ! hasSelf, "this pattern's other note rows");
    auto g = rowGhosts (song, others, p.getLengthTicks());
    check (g.size() == 1 && g[0].note == 40 && g[0].rowId == bass, "ghosts are the other rows' notes");
    check (allNoteRows (song).size() >= others.size() + 1, "every note row in the pool");
    check (RowRef::fromKey (RowRef { "p1", "r2" }.key()).rowId == "r2", "row refs round trip");

    const SongKey cMajor { 0, Scale::major };
    check (foldedRows (Fold::off, cMajor, {}, {}).size() == 128, "fold off shows every row");
    auto sc = foldedRows (Fold::scale, cMajor, { 61 }, {});
    check (std::find (sc.begin(), sc.end(), 61) != sc.end() && std::find (sc.begin(), sc.end(), 63) == sc.end() && sc.size() == 76, "scale fold keeps out-of-key notes' rows");
    auto used = foldedRows (Fold::used, cMajor, { 64, 64 }, { 40 });
    check (used == std::vector<int> { 40, 64 }, "used fold: the row's and the ghosts' notes");
    check (foldedRows (Fold::used, cMajor, {}, {}).size() == 128, "used fold on an empty row shows everything");
}

void testPlayheadInPattern()
{
    std::printf ("Playhead inside a pattern: stopped, off its clips, ruler clicks\n");
    auto doc = createNewSong();
    SongEditor ed (*doc);
    auto kit = doc->getSong().getTracks().front();
    const auto lane = kit.getLanes().front().getId();
    const auto p = doc->getSong().getPatterns().front();
    const auto len = p.getLengthTicks();
    auto rest = [&] (juce::int64 t) { return restingPlayhead (doc->getSong(), p, t); };
    auto click = [&] (juce::int64 t, juce::int64 now) { return songTickForPattern (doc->getSong(), p, t, now); };

    ed.setPlayMode (PlayMode::pattern);
    check (rest (0).tick == 0 && rest (0).onClip && rest (len + 240).tick == 240, "Pattern mode: always shown, looping");
    check (click (480, len * 3) == 480 && click (len, 0) == len - 1, "Pattern mode: a click counts from the pattern's start and stays inside it");

    ed.setPlayMode (PlayMode::song);
    check (rest (240).tick == 240 && ! rest (240).onClip && click (480, 0) == 480, "Song mode with no clips: counts from the song's start");

    ed.setClipBounds (ed.addPatternClip (lane, p.getId(), len * 4), len * 4, len * 2, 0);   // plays the pattern twice
    check (playheadInPattern (doc->getSong(), p, 0) == -1, "off the clip the pattern is not playing");
    check (rest (0).tick == 0 && ! rest (0).onClip, "before the clip: rests at its start");
    check (rest (len * 9).tick == len - 1 && ! rest (len * 9).onClip, "after the clip: rests at its end");
    check (rest (len * 5 + 240).tick == 240 && rest (len * 5 + 240).onClip, "on the clip: where the pattern would play");
    check (click (480, 0) == len * 4 + 480, "a click from before the clip goes into its first repeat");
    check (click (480, len * 9) == len * 5 + 480, "a click from after the clip goes into its last repeat");
    check (click (0, len * 5 - 1) == len * 4 && click (len - 1, len * 5) == len * 6 - 1, "a drag stays in the same repeat");
}
} // namespace

void testNoteEdges()
{
    std::printf ("Piano roll: where a note's right edge stretches it (press and hover pointer)\n");
    for (auto t : { Tool::draw, Tool::paint, Tool::smart, Tool::select })
        check (edgeStretches (t, false, false, false), nameOf (t) + " stretches from the edge");
    for (auto t : { Tool::slice, Tool::slip, Tool::mute, Tool::erase, Tool::playback })
        check (! edgeStretches (t, false, false, false), nameOf (t) + " does its own thing on the edge");
    for (auto t : allTools)
        check (! edgeStretches (t, true, false, false) && ! edgeStretches (t, false, false, true), nameOf (t) + ": Ctrl selects, right-click deletes");
    check (edgeStretches (Tool::draw, false, true, false) && ! edgeStretches (Tool::select, false, true, false), "Shift only matters to Select");
}

int runPatternTests (int& checks, int& failures)
{
    testKeys();
    testCells();
    testPianoRollEdits();
    testNotesAt();
    testScales();
    testChords();
    testGhostsAndFold();
    testNoteEdges();
    testPlayheadInPattern();
    checks += pchecks;
    failures += pfailures;
    return pfailures;
}
