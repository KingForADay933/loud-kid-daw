// LKA Campus: step grid and piano roll logic, without any drawing (Specs 6 and 13). AGPLv3.
//
// The grid and the piano roll edit the same notes (Spec 6 stores every step as a note at a
// tick). Everything here is plain functions on the model, so it is tested headless
// (app/tests/PatternTests.cpp) and both panels share one set of rules.
#pragma once
#include "Editor.h"

namespace campus::patterns
{
// ---- Song key (Spec 6, Spec 13 "Keep in key") ----------------------------------------------

/** Phase 1 scales: major and natural minor of each of the 12 roots. */
struct SongKey
{
    int root = 0;          // pitch class, C = 0
    bool minor = false;
    static SongKey of (const Song&);
    juce::String name() const;   // "C minor"
};

bool inKey (int note, SongKey);
/** The note itself if it is in key, else the nearest in-key note above it (Spec 13). */
int snapUpInKey (int note, SongKey);
/** Moves a note by scale steps (Keep in key on). An out-of-key note first lands on the scale
    note in the direction of travel. Clamped to 0..127. */
int stepInKey (int note, int steps, SongKey);
/** "C4" for MIDI 60 (the starter kit's keys are tuned to C4, its 808s to C2). */
juce::String noteName (int note);
/** The note picker's list (Spec 6): the key's scale notes from an octave below to an octave
    above `around` first, then the other notes of that range. */
std::vector<int> pickerNotes (int around, SongKey);

// ---- Grid cells (Spec 6, Spec 13 "Notes the grid cannot show") -----------------------------

struct StepCell
{
    bool on = false;        // a note starts inside this step
    int velocity = 0;       // of the top note
    int note = -1;          // top note's pitch (note rows)
    int extra = 0;          // further notes starting in this step ("+2" badge)
    bool offStep = false;   // a note starts between steps (the notch)
    bool held = false;      // covered by a longer note that started earlier
    bool slide = false;
    int topIndex = -1;      // index of the top note in the pattern's note list
};

int stepCount (const Pattern&);
std::vector<StepCell> rowCells (const Pattern&, const juce::String& rowId);
/** Rows that have no steps in this pattern are drawn dimmed (Spec 6). */
bool rowIsEmpty (const Pattern&, const juce::String& rowId);

/** The step-size menu (Spec 6): ticks and labels. */
struct StepChoice { juce::int64 ticks; const char* label; };
const std::vector<StepChoice>& stepChoices();

// ---- Piano roll (Spec 13) -----------------------------------------------------------------

/** The snap menu: 1/32, 1/16 (default), 1/16 triplet, 1/8, 1/4, 1 bar. */
struct SnapChoice { juce::int64 ticks; const char* label; };
const std::vector<SnapChoice>& snapChoices();
/** The New note length menu (Spec 13 default 1/4). */
const std::vector<SnapChoice>& lengthChoices();

/** Nearest grid line (rounding, as a quantize does). */
juce::int64 roundToGrid (juce::int64 tick, juce::int64 grid);
/** The grid line at or before the tick (where a click draws). */
juce::int64 floorToGrid (juce::int64 tick, juce::int64 grid);

struct RowNote { int index; NoteData data; };
/** The notes of one row, with their indices in the pattern. */
std::vector<RowNote> rowNotes (const Pattern&, const juce::String& rowId);

/** Selection edits. Each is one undo step and returns the notes' new indices. */
std::vector<int> transpose (SongEditor&, const Pattern&, const std::vector<int>& indices, int steps, bool keepInKey, SongKey);
std::vector<int> shiftOctave (SongEditor&, const Pattern&, const std::vector<int>& indices, int octaves);
std::vector<int> nudge (SongEditor&, const Pattern&, const std::vector<int>& indices, juce::int64 ticks);
/** Q: the starts snap to the nearest grid line (the whole row when indices is empty). */
std::vector<int> quantize (SongEditor&, const Pattern&, const juce::String& rowId, std::vector<int> indices, juce::int64 grid);
/** Ctrl+D: a copy right after the selection. Returns the copies. */
std::vector<int> duplicateAfter (SongEditor&, const Pattern&, const std::vector<int>& indices);
/** Moves notes by a time and pitch offset (a drag). With keep in key, notes landing out of
    key go up to the next in-key note. */
std::vector<int> moveBy (SongEditor&, const Pattern&, const std::vector<int>& indices, juce::int64 dTicks, int dSemis, bool keepInKey, SongKey, bool copy);
} // namespace campus::patterns
