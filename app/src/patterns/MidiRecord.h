// LKA Campus: recording a MIDI keyboard into patterns (Spec 16). AGPLv3.
//
// Headless: the window feeds it the keyboard's messages with their positions (already
// latency-compensated by the transport) and it writes ordinary pattern notes, so the tests in
// app/tests/MidiRecordTests.cpp drive it without a device.
//
//   Pattern mode: notes go into the armed track's current pattern; each loop cycle is one undo
//                 step (overdub, or Replace: the cycle clears the rows it plays on first).
//   Song mode:    the pass becomes new patterns over the recorded range, one per 16 bars,
//                 each with a clip on the track, as one undo step.
#pragma once
#include "PatternLogic.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include <algorithm>
#include <map>
#include <memory>
#include <optional>

namespace campus::patterns
{
/** Pairs note-ons with note-offs, and the sustain pedal (CC 64) with both, into notes. */
class NoteAssembler
{
public:
    struct Played
    {
        juce::int64 start = 0, end = 0;
        int note = 60, velocity = 100;
        juce::String row;            // see rowForNote(): a row id, "pad:<name>" or "new-note"
    };
    void noteOn (juce::int64 tick, int note, int velocity, const juce::String& row);
    void noteOff (juce::int64 tick, int note);
    void pedal (juce::int64 tick, bool down);
    /** Notes that started before `boundary`: finished ones as played, held ones ending at the
        boundary (Spec 16: cut at the pattern's end, never restarted). Each note is returned once. */
    std::vector<Played> takeStartedBefore (juce::int64 boundary);
    /** Everything left; notes still held end at `tick`. */
    std::vector<Played> takeAll (juce::int64 tick);
    /** Ends every note still sounding at `tick` (stop). */
    void closeHeld (juce::int64 tick);
    bool empty() const { return done.empty() && std::none_of (held.begin(), held.end(), [] (const Held& h) { return ! h.taken; }); }

private:
    struct Held { Played p; bool keyDown = true; bool taken = false; };
    void end (size_t index, juce::int64 tick);
    std::vector<Held> held;
    std::vector<Played> done;
    bool pedalDown = false;
};

/** Where a played note lands (Spec 16 "Which row a note lands on"). `chosenRow` is the row the
    user picked (grid row name, piano roll row); empty for none. Returns a row id, or
    "pad:<pad>" for a Talent Show pad that has no hit row yet, or "new-note" when the track has
    no note row; empty to drop the note (a Talent Show key outside the pads with no note row). */
juce::String rowForNote (const Track&, const juce::String& chosenRow, int note);
/** The channel live keyboard notes need: a Talent Show chromatic pad's own (2-16) when a note row
    is chosen, else 0 (as played). */
int liveChannelFor (const Track&, const juce::String& chosenRow);
/** The note row a keyboard plays into on this track (the chosen one when it is a note row, else
    the first), or empty. Used for Song-mode passes and live routing. */
juce::String chosenNoteRow (const Track&, const juce::String& chosenRow);

class MidiRecordSession
{
public:
    struct Options
    {
        bool replace = false;               // Replace instead of overdub (record menu)
        bool quantize = false;              // "Quantize as I play"
        juce::int64 quantizeTicks = 240;    // the snap
    };

    /** Pattern mode: into `patternId` (the track's current pattern). */
    static std::unique_ptr<MidiRecordSession> forPattern (SongDocument&, const juce::String& trackId, const juce::String& patternId, Options);
    /** Song mode: the pass started at `fromTick`; `range` (selection or punch, ticks) keeps only
        the notes inside it. */
    static std::unique_ptr<MidiRecordSession> forSong (SongDocument&, const juce::String& trackId, juce::int64 fromTick,
                                                       std::optional<std::pair<juce::int64, juce::int64>> range, Options);

    /** One keyboard message at `tick` (Pattern mode: the position inside the transport's loop,
        which this unwraps; negative during the count-in). Call in arrival order. */
    void add (const juce::MidiMessage&, juce::int64 tick, const juce::String& chosenRow);
    /** Pattern mode: commits every cycle that has ended by `nowTick` (same clock as add). */
    void advance (juce::int64 nowTick);
    /** Stop: commits what is left. Returns a line for the help strip. */
    juce::String finish (juce::int64 stopTick);
    /** Ctrl+Period: takes off everything this pass added. */
    void discard();

    bool isPatternMode() const { return patternMode; }
    const juce::String& getTrackId() const { return trackId; }
    const juce::String& getPatternId() const { return patternId; }
    int notesAdded() const { return added; }
    int cyclesCommitted() const { return undoSteps; }
    /** The tick inside the loop where the last cycle ends, unwrapped (tests). */
    juce::int64 unwrap (juce::int64 rawTick);

private:
    MidiRecordSession (SongDocument& d) : doc (d) {}
    void commitCycle (int cycle);
    /** Creates the rows that "pad:" and "new-note" stand for. Inside an open command. */
    juce::String resolveRow (const juce::String& choice);

    SongDocument& doc;
    juce::String trackId, patternId;
    bool patternMode = true, finished = false;
    Options options;
    NoteAssembler notes;
    juce::int64 length = 3840;                 // Pattern mode: the pattern's length
    juce::int64 lastRaw = 0, offset = 0;       // unwrapping the transport's loop
    int nextCycle = 0;                         // first cycle not yet committed
    juce::int64 fromTick = 0;                  // Song mode
    std::optional<std::pair<juce::int64, juce::int64>> range;
    std::map<juce::String, juce::String> madeRows;
    int added = 0, undoSteps = 0;
};

/** Song mode's split (Spec 6: the longest pattern is 16 bars): bar-aligned chunks from `from`
    to `to`, each at most `maxBars` long. */
std::vector<std::pair<juce::int64, int>> songChunks (juce::int64 from, juce::int64 to, juce::int64 ticksPerBar, int maxBars = 16);
} // namespace campus::patterns
