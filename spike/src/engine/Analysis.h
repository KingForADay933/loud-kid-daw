// LKA Campus engine spike. AGPLv3. See LICENSE.md at the repo root.
#pragma once
#include <juce_core/juce_core.h>
#include <vector>

namespace campus
{
struct BurstHit
{
    bool found = false;
    double position = 0;   // frame index in the recording, sub-sample (parabolic peak)
    double snr = 0;        // correlation peak / RMS of the correlation in the window
    bool inverted = false; // polarity flipped somewhere in the loop
};

/** Finds a known burst near an expected position by cross-correlation. */
inline BurstHit findBurst (const float* x, int64_t length, const std::vector<float>& burst,
                           int64_t expected, int64_t radius)
{
    BurstHit hit;
    const auto len = (int64_t) burst.size();
    const int64_t lo = juce::jmax<int64_t> (0, expected - radius);
    const int64_t hi = juce::jmin<int64_t> (length - len, expected + radius);
    if (hi <= lo) return hit;

    std::vector<double> corr ((size_t) (hi - lo + 1));
    double sumSq = 0, best = 0;
    int64_t bestAt = -1;
    for (int64_t t = lo; t <= hi; ++t)
    {
        double c = 0;
        for (int64_t i = 0; i < len; ++i)
            c += (double) burst[(size_t) i] * (double) x[t + i];
        corr[(size_t) (t - lo)] = c;
        sumSq += c * c;
        if (std::abs (c) > best) { best = std::abs (c); bestAt = t; }
    }
    if (bestAt < 0) return hit;

    const double rms = std::sqrt (sumSq / (double) corr.size());
    hit.snr = rms > 0 ? best / rms : 0;
    hit.inverted = corr[(size_t) (bestAt - lo)] < 0;
    double offset = 0;
    if (bestAt > lo && bestAt < hi)
    {
        const double sign = hit.inverted ? -1.0 : 1.0;
        const double a = sign * corr[(size_t) (bestAt - lo - 1)];
        const double b = sign * corr[(size_t) (bestAt - lo)];
        const double c = sign * corr[(size_t) (bestAt - lo + 1)];
        const double denom = a - 2 * b + c;
        if (std::abs (denom) > 1e-12)
            offset = juce::jlimit (-0.5, 0.5, 0.5 * (a - c) / denom);
    }
    hit.position = (double) bestAt + offset;
    hit.found = hit.snr > 8.0;
    return hit;
}

/** Median of a small list. */
inline double median (std::vector<double> v)
{
    if (v.empty()) return 0;
    std::sort (v.begin(), v.end());
    const auto m = v.size() / 2;
    return v.size() % 2 ? v[m] : 0.5 * (v[m - 1] + v[m]);
}
}
