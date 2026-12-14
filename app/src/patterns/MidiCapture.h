// LKA Campus: MIDI capture, getting back what was played without pressing record (Spec 19). AGPLv3.
//
// Headless: the window hands it the keyboard history (Transport::recentMidi) and it writes
// ordinary pattern notes through MidiRecordSession, so a capture lands exactly as a Spec 16
// pass would have. Tested in app/tests/MidiRecordTests.cpp.
#pragma once
#include "MidiRecord.h"
#include "Transport.h"

namespace campus::patterns
{
using TimedMidi = Transport::TimedMidi;

/** Messages played since play started (they arrived while playing, at or after `playStartMs`). */
std::vector<TimedMidi> playedSince (const std::vector<TimedMidi>& history, double playStartMs);
/** The last phrase: the notes after the last stretch of `gapMs` with no keyboard activity. */
std::vector<TimedMidi> lastPhrase (const std::vector<TimedMidi>& history, double gapMs = 2000.0);

struct CaptureMidiResult
{
    bool ok = false;
    juce::String message;       // for the help strip
    juce::String patternId;     // the pattern the notes went into
    int notes = 0;
};

/** Capture while playing: `played` (with their audible positions) go in as a Spec 16 pass would
    have put them: into `patternId` in Pattern mode (each loop cycle overdubbed), or into new
    pattern clips from `fromTick` in Song mode. One undo step, "Capture MIDI". */
CaptureMidiResult capturePlayed (SongDocument&, const juce::String& trackId, const std::vector<TimedMidi>& played,
                                 bool patternMode, const juce::String& patternId, juce::int64 fromTick, juce::int64 nowTick,
                                 const juce::String& chosenRow);

/** Capture while stopped: a new pattern from the phrase, at the song's tempo, the first note on
    beat 1, sized to whole bars (1 to `maxBars`; later notes are left out). No tempo guessing. */
CaptureMidiResult capturePhrase (SongDocument&, const juce::String& trackId, const std::vector<TimedMidi>& phrase,
                                 const juce::String& chosenRow, int maxBars = 8);
} // namespace campus::patterns
