// LKA Campus waveform overview data. AGPLv3.
#include "WavePeaks.h"
#include <cmath>

namespace campus::wave
{
namespace
{
constexpr float scale = 32767.0f;

std::int16_t toInt (float v) noexcept
{
    return (std::int16_t) std::lround (juce::jlimit (-1.0f, 1.0f, v) * scale);
}

float toFloat (std::int16_t v) noexcept { return (float) v / scale; }
} // namespace

int Peaks::levelFor (double samplesPerColumn) noexcept
{
    int level = 0;
    while (level + 1 < numLevels && (double) binSize (level + 1) <= samplesPerColumn) ++level;
    return level;
}

void Peaks::gather (int ch, int level, juce::int64 from, juce::int64 to, Acc& acc) const
{
    // Whole values at this level cover the middle of the range; the leftovers at each end are
    // read from the level below, so a column never shows audio from outside itself (bar the
    // 16-sample values at the very ends).
    if (to <= from) return;
    const auto& bins = channels[(size_t) ch][(size_t) level];
    const juce::int64 size = binSize (level);
    const auto count = (juce::int64) bins.size();
    auto first = level == 0 ? from / size : (from + size - 1) / size;
    auto last = level == 0 ? (to + size - 1) / size : to / size; // exclusive
    if (level > 0 && last <= first)
    {
        gather (ch, level - 1, from, to, acc);
        return;
    }
    if (level > 0)
    {
        gather (ch, level - 1, from, first * size, acc);
        gather (ch, level - 1, last * size, to, acc);
    }
    first = juce::jlimit<juce::int64> (0, count, first);
    last = juce::jlimit<juce::int64> (first, count, last);
    for (auto b = first; b < last; ++b)
    {
        const auto& v = bins[(size_t) b];
        const float lo = toFloat (v[0]), hi = toFloat (v[1]);
        if (acc.weight == 0.0) { acc.lo = lo; acc.hi = hi; }
        else { acc.lo = juce::jmin (acc.lo, lo); acc.hi = juce::jmax (acc.hi, hi); }
        const double r = toFloat (v[2]);
        acc.sq += r * r * (double) size;
        acc.weight += (double) size;
    }
}

Column Peaks::get (int channel, double fromSample, double toSample) const
{
    if (isEmpty()) return {};
    if (toSample < fromSample) std::swap (fromSample, toSample);
    if (toSample <= 0.0 || fromSample >= (double) lengthInSamples) return {};
    const auto from = juce::jmax<juce::int64> (0, (juce::int64) std::floor (fromSample));
    const auto to = juce::jlimit<juce::int64> (from + 1, lengthInSamples, (juce::int64) std::ceil (toSample));
    const int level = levelFor ((double) (to - from));

    Column out;
    double sq = 0.0;
    int n = 0;
    const int firstCh = channel >= 0 ? juce::jmin (channel, numChannels() - 1) : 0;
    const int lastCh = channel >= 0 ? firstCh : numChannels() - 1;
    for (int ch = firstCh; ch <= lastCh; ++ch)
    {
        Acc acc;
        gather (ch, level, from, to, acc);
        if (acc.weight <= 0.0) continue;
        out.lo = n == 0 ? acc.lo : juce::jmin (out.lo, acc.lo);
        out.hi = n == 0 ? acc.hi : juce::jmax (out.hi, acc.hi);
        sq += acc.sq / acc.weight;
        ++n;
    }
    if (n == 0) return {};
    out.rms = (float) std::sqrt (sq / n);
    out.valid = true;
    return out;
}

Peaks::Builder::Builder (int numChannels)
    : acc ((size_t) juce::jmax (1, numChannels)), base ((size_t) juce::jmax (1, numChannels))
{
}

void Peaks::Builder::flush()
{
    if (filled == 0) return;
    for (size_t ch = 0; ch < acc.size(); ++ch)
    {
        auto& a = acc[ch];
        base[ch].push_back ({ toInt (a.lo), toInt (a.hi), toInt ((float) std::sqrt (a.sq / filled)) });
        a = {};
    }
    filled = 0;
}

void Peaks::Builder::add (const float* const* data, int numSamples)
{
    for (int i = 0; i < numSamples; ++i)
    {
        for (size_t ch = 0; ch < acc.size(); ++ch)
        {
            const float v = data[ch][i];
            auto& a = acc[ch];
            if (filled == 0) { a.lo = v; a.hi = v; }
            else { a.lo = juce::jmin (a.lo, v); a.hi = juce::jmax (a.hi, v); }
            a.sq += (double) v * v;
        }
        if (++filled == baseBin) flush();
    }
    total += numSamples;
}

Peaks Peaks::Builder::finish (double rate)
{
    flush();
    Peaks p;
    p.sampleRate = rate;
    p.lengthInSamples = total;
    p.channels.resize (base.size());
    for (size_t ch = 0; ch < base.size(); ++ch)
    {
        auto& levels = p.channels[ch];
        levels[0] = std::move (base[ch]);
        for (int l = 1; l < numLevels; ++l)
        {
            const auto& below = levels[(size_t) l - 1];
            auto& here = levels[(size_t) l];
            here.reserve (below.size() / levelFactor + 1);
            for (size_t i = 0; i < below.size(); i += levelFactor)
            {
                const auto end = juce::jmin (below.size(), i + levelFactor);
                std::int16_t lo = below[i][0], hi = below[i][1];
                double sq = 0.0;
                for (auto j = i; j < end; ++j)
                {
                    lo = juce::jmin (lo, below[j][0]);
                    hi = juce::jmax (hi, below[j][1]);
                    const double r = toFloat (below[j][2]);
                    sq += r * r;
                }
                here.push_back ({ lo, hi, toInt ((float) std::sqrt (sq / (double) (end - i))) });
            }
        }
    }
    base.clear();
    return p;
}
} // namespace campus::wave
