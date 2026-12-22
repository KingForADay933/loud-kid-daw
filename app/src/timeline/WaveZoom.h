// LKA Campus: waveform height per track (Pro Tools' vertical audio zoom). AGPLv3.
//
// How tall a track's waveforms are drawn inside its clips. A picture setting only: nothing here
// reaches the engine, the clip gain or an export. Kept as whole steps so that stretching and
// then squashing by the same number of presses always lands back on exactly 1x.
#pragma once
#include <juce_core/juce_core.h>
#include <cmath>

namespace campus::wavezoom
{
/** Two steps double the height. From a quarter of the normal height to 32 times it. */
constexpr int stepsPerDouble = 2, minSteps = -2 * stepsPerDouble, maxSteps = 5 * stepsPerDouble;

constexpr int clampSteps (int steps) noexcept { return steps < minSteps ? minSteps : steps > maxSteps ? maxSteps : steps; }

inline float scaleFor (int steps) noexcept { return (float) std::pow (2.0, (double) clampSteps (steps) / stepsPerDouble); }

/** "1x", "1.4x", "0.25x". */
inline juce::String label (int steps)
{
    const double s = scaleFor (steps);
    if (std::abs (s - std::round (s)) < 0.001) return juce::String (juce::roundToInt (s)) + "x";
    return juce::String (s, s < 1.0 ? 2 : 1).trimCharactersAtEnd ("0") + "x";
}
} // namespace campus::wavezoom
