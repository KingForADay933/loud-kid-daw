// LKA Campus: step grid and piano roll logic, without any drawing (Specs 6 and 13). AGPLv3.
//
// The grid and the piano roll edit the same notes (Spec 6 stores every step as a note at a
// tick). Everything here is plain functions on the model, so it is tested headless
// (app/tests/PatternTests.cpp) and both panels share one set of rules.
#pragma once
#include "Editor.h"
#include "Tools.h"

namespace campus::patterns
{
// ---- Song key (Spec 6, Spec 13 "Keep in key") ----------------------------------------------

/** The song key's scales (Spec 6 had major and natural minor; Spec 15 adds seven more). The song
    file's key "scale" holds the scale's id ("major", "minor", "harmonic minor", ...). */
enum class Scale { major, minor, harmonicMinor, dorian, phrygian, mixolydian, majorPentatonic, minorPentatonic, blues };

struct ScaleInfo
{
    Scale scale;
    const char* id;             // in the song file, and shown after the root: "C harmonic minor"
    std::vector<int> steps;     // semitones above the root
};
/** The nine scales, in the key picker's order. */
const std::vector<ScaleInfo>& scales();
const ScaleInfo& infoOf (Scale);
/** Unknown or empty ids read as major (a song from a later Campus with a scale this one lacks). */
Scale scaleFromId (const juce::String&);

struct SongKey
{
    int root = 0;          // pitch class, C = 0
    Scale scale = Scale::major;
    static SongKey of (const Song&);
    juce::String name() const;   // "C minor", "F# major pentatonic"
    const std::vector<int>& steps() const { return infoOf (scale).steps; }
    bool isSevenNote() const { return steps().size() == 7; }
    /** The 7-note scale chords are built from: the key itself, or for pentatonic and blues keys
        the parent major (major pentatonic) or natural minor (minor pentatonic, blues). */
    SongKey chordKey() const;
    /** Whether chord names spell with flats (keys whose relative major is F, Bb, Eb, Ab or Db). */
    bool prefersFlats() const;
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
    int rollTicks = 0;      // the top note's roll (0 = none), and how many hits it plays
    int rollHits = 1;
    int rollVelocity = 0, rollPitch = 0;
    bool muted = false;     // the top note is muted (format 10: set in the piano roll)
};

int stepCount (const Pattern&);
std::vector<StepCell> rowCells (const Pattern&, const juce::String& rowId);
/** Rows that have no steps in this pattern are drawn dimmed (Spec 6). */
bool rowIsEmpty (const Pattern&, const juce::String& rowId);

/** The step-size menu (Spec 6): ticks and labels. */
struct StepChoice { juce::int64 ticks; const char* label; };
const std::vector<StepChoice>& stepChoices();

// ---- Rolls (step-grid ratchets, format 8) -------------------------------------------------

/** What a roll does to a note: its rate (one of rollRates, 0 = no roll), its velocity ramp
    (-100 fade out .. 100 fade in) and its pitch ramp (semitones, note rows only). */
struct RollSettings
{
    int ticks = 120;       // 1/32
    int velocity = 0;
    int pitch = 0;
    bool operator== (const RollSettings&) const = default;
};
/** The roll menu's rates, slowest first: 1/16, 1/16 T, 1/32, 1/32 T, 1/64, 1/64 T. */
const std::vector<StepChoice>& rollChoices();
/** "1/32 T", or "off" for 0. */
juce::String rollLabel (int ticks);
/** How many hits a roll plays over a note of this length (1 without a roll). */
int rollHits (juce::int64 lengthTicks, int rollTicks);
/** R on a grid step: the next roll for a note of this length. Steps through the rates that
    split the note into equal hits (a 1/16 step: 1/32, 1/32 T, 1/64, 1/64 T), then off. */
int nextRollTicks (juce::int64 lengthTicks, int currentTicks);
/** Sets (or, with ticks 0, clears) the roll of these notes. One undo step. */
void setRoll (SongEditor&, const Pattern&, const std::vector<int>& indices, RollSettings);
/** A step's roll: every note of the row that starts in the step gets it. An empty step is
    turned on first (one undo step with the roll). */
void setStepRoll (SongDocument&, const juce::String& patternId, const juce::String& rowId, int step, RollSettings);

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
/** The notes of one row sounding at a tick (Alt+click, Spec 13): muted notes and any past the
    pattern's end are left out, and of two on one pitch only the later-starting one is kept. */
std::vector<RowNote> notesAt (const Pattern&, const juce::String& rowId, juce::int64 tick);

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

// ---- Ghost notes and fold (Spec 15) ---------------------------------------------------------

/** A note drawn faintly behind the edited row. Never selectable, never played. */
struct Ghost
{
    juce::int64 tick = 0, length = 0;
    int note = 60;
    juce::String patternId, rowId;   // where it lives (empty for vocal ghosts)
    juce::String colour;             // hex, the owning track's (or take's) colour
};

/** A note row anywhere in the pool: "pattern id/row id". */
struct RowRef
{
    juce::String patternId, rowId;
    juce::String key() const { return patternId + "/" + rowId; }
    static RowRef fromKey (const juce::String& k) { return { k.upToFirstOccurrenceOf ("/", false, false), k.fromFirstOccurrenceOf ("/", false, false) }; }
};

/** "This pattern" ghosts: every other note row of the pattern. */
std::vector<RowRef> otherNoteRows (const Song&, const Pattern&, const juce::String& rowId);
/** Every note row of every pattern in the pool, for "Choose rows..." (pattern order, then rows). */
std::vector<RowRef> allNoteRows (const Song&);
/** The notes of those rows, in the edited pattern's ticks (only what starts before `lengthTicks`). */
std::vector<Ghost> rowGhosts (const Song&, const std::vector<RowRef>&, juce::int64 lengthTicks);

enum class Fold { off, scale, used };
/** The rows the piano roll shows, low to high. Off: all 128. Scale: in-key rows plus rows that
    hold an out-of-key note. Used: rows holding a note of the row or its ghosts (all rows when
    there are none, so an empty row can still be drawn on). */
std::vector<int> foldedRows (Fold, SongKey, const std::vector<int>& rowNotesUsed, const std::vector<int>& ghostNotesUsed);

// ---- Note edges ----------------------------------------------------------------------------

/** True when pressing a note's right edge in the piano roll stretches it (rather than selecting,
    deleting, muting, slicing, ...). The press and the hover pointer both ask this, so the
    left-right arrows show exactly where a drag would stretch. */
bool edgeStretches (Tool, bool ctrlDown, bool shiftDown, bool rightButton);

// ---- The playhead inside a pattern ----------------------------------------------------------

/** Where the song position `songTick` falls inside a pattern, or -1 in Song mode when no clip of
    the pattern is there. Pattern mode loops the pattern from tick 0. */
juce::int64 playheadInPattern (const Song&, const Pattern&, juce::int64 songTick);

struct RestingPlayhead
{
    juce::int64 tick = -1;   // inside the pattern; -1 = nothing to show (no pattern)
    bool onClip = true;      // false: Song mode, and the song's playhead is not on a clip of this pattern
};
/** Where the piano roll shows the playhead while stopped. Off the pattern's clips it rests at the
    nearest edge of the nearest clip; with no clips at all it counts from the song's start. */
RestingPlayhead restingPlayhead (const Song&, const Pattern&, juce::int64 songTick);

/** The song position that puts the playhead on `patternTick` (a click on the piano roll's ruler).
    Song mode keeps to the repeat the playhead is in, else takes the nearest place a clip plays that
    tick, else the nearest clip edge. With no clips the pattern counts from the song's start. */
juce::int64 songTickForPattern (const Song&, const Pattern&, juce::int64 patternTick, juce::int64 songTick);
} // namespace campus::patterns
