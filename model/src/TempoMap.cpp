// LKA Campus session model: tempo map. AGPLv3.
#include "TempoMap.h"
#include <cmath>

namespace campus
{
TempoMap::TempoMap (double b, double sr, int num, int den)
    : bpm (b > 0 ? b : 120.0), sampleRate (sr > 0 ? sr : 48000.0),
      numerator (num > 0 ? num : 4), denominator (den > 0 ? den : 4) {}

TempoMap TempoMap::fromSong (const juce::ValueTree& song)
{
    auto tempo = song.getChildWithName (P::tempo).getChild (0);
    auto sig = song.getChildWithName (P::timeSignature).getChild (0);
    return TempoMap (tempo.getProperty (P::bpm, 140.0), song.getProperty (P::sampleRate, 48000),
                     sig.getProperty (P::numerator, 4), sig.getProperty (P::denominator, 4));
}

juce::int64 TempoMap::ticksToSamples (juce::int64 ticks) const
{
    const double samplesPerTick = 60.0 * sampleRate / (bpm * (double) ticksPerQuarter);
    return (juce::int64) std::llround ((double) ticks * samplesPerTick);
}

juce::int64 TempoMap::samplesToTicks (juce::int64 samples) const
{
    const double ticksPerSample = bpm * (double) ticksPerQuarter / (60.0 * sampleRate);
    return (juce::int64) std::llround ((double) samples * ticksPerSample);
}

juce::int64 TempoMap::ticksPerBar() const
{
    return ticksPerQuarter * 4 * numerator / denominator;
}
} // namespace campus
