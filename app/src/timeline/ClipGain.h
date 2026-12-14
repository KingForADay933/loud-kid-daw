// LKA Campus timeline: clip gain and clip FX edits that are not single model commands (Spec 17).
// AGPLv3. Headless, so the timeline tests can run them.
#pragma once
#include "GainLine.h"
#include "TimelineEdits.h"

namespace campus::clipgain
{
/** Where a level sits on a clip's height, 0 (bottom) to 1 (top): 0 dB at three quarters, +36 dB
    at the top, -144 dB at the bottom, more room for the levels people use (-30 to +6 dB). */
double dbToFrac (double db);
double fracToDb (double frac);

/** The clip's own gain plus its line at a file sample, in dB. */
double totalDbAt (const Clip&, juce::int64 fileSample);
/** As a linear factor (0 at -144 dB). */
float gainAt (const Clip&, juce::int64 fileSample);

/** "-2.0 dB", "+3.5 dB", "0.0 dB". */
juce::String readout (double db);

/** Ctrl+Shift+Up / Down (Spec 17): each clip's gain by deltaDb (its line keeps its shape), one
    undo step. Returns how many clips changed. */
int nudgeClips (SongDocument&, const juce::StringArray& clipIds, double deltaDb);
/** The same keys with a time range: the gain line moves by deltaDb inside the range on every
    audio clip there (take lane clips on Vocal tracks too), with points added at its edges.
    rampSamples: the slope from the old level outside to the new one. Returns how many clips. */
int nudgeRange (SongDocument&, const TimeRange&, double deltaDb, juce::int64 rampSamples);

/** The clips a range reaches: audio clips on the range's tracks (lanes and take lanes). */
std::vector<Clip> audioClipsIn (const Song&, const TimeRange&);

/** Insert / delete time (Spec 17): comp FX ranges move with the comp. Called inside the edit's
    command. Samples. */
void insertTimeInFxRanges (const Track&, juce::int64 at, juce::int64 length, juce::UndoManager*);
void deleteTimeInFxRanges (const Track&, juce::int64 start, juce::int64 end, juce::UndoManager*);
} // namespace campus::clipgain
