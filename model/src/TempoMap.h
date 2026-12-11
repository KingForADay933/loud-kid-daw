// LKA Campus session model: converting beat positions and sample positions (Spec 1). AGPLv3.
#pragma once
#include "Schema.h"

namespace campus
{
/** Converts between ticks (960 per quarter note) and samples at the song's rate.
    Phase 1 has one tempo and one time signature per song (Spec 1 open question default),
    so only the first point of each map is used. Later phases add tempo changes here. */
class TempoMap
{
public:
    TempoMap (double bpm, double sampleRate, int numerator = 4, int denominator = 4);
    static TempoMap fromSong (const juce::ValueTree& song);

    juce::int64 ticksToSamples (juce::int64 ticks) const;
    juce::int64 samplesToTicks (juce::int64 samples) const;
    juce::int64 ticksPerBar() const;

    double getBpm() const { return bpm; }
    double getSampleRate() const { return sampleRate; }

private:
    double bpm, sampleRate;
    int numerator, denominator;
};
} // namespace campus
