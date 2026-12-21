// LKA Campus: waveform overview data for the timeline (detailed waveforms). AGPLv3.
//
// A file is read once, off the message thread, into a small pyramid of peaks: per channel, the
// lowest sample, the highest sample and the loudness (RMS) of every 16 samples, then of every
// 128, 1,024, 8,192 and 65,536. Drawing asks for one column at a time ("what is in samples
// a..b?") and is answered from the coarsest level that still has at least one value per column,
// with the ends of the column read from finer levels, so a column costs a few dozen reads
// whether the clip is zoomed all the way in or out, and never shows audio from outside itself.
//
// 16 samples is finer than one screen pixel at the timeline's deepest zoom (a 1/64 note is
// about 36 px, so a pixel is roughly 20 to 80 samples), so zooming in shows real detail instead
// of wide steps. Values are kept as 16-bit numbers: about 6.5 MB for three minutes of stereo
// at 48 kHz.
//
// Headless (no drawing), so CampusTimelineTests can check it.
#pragma once
#include <juce_core/juce_core.h>
#include <array>
#include <cstdint>
#include <vector>

namespace campus::wave
{
/** What one column of the waveform shows: the sample range and the loudness under it. */
struct Column
{
    float lo = 0.0f, hi = 0.0f, rms = 0.0f;
    bool valid = false; // false = the column is outside the file
};

class Peaks
{
public:
    static constexpr int baseBin = 16, levelFactor = 8, numLevels = 5;
    static constexpr int binSize (int level) noexcept
    {
        int s = baseBin;
        for (int i = 0; i < level; ++i) s *= levelFactor;
        return s;
    }

    double sampleRate = 48000.0;
    juce::int64 lengthInSamples = 0;

    int numChannels() const noexcept { return (int) channels.size(); }
    bool isEmpty() const noexcept { return lengthInSamples <= 0 || channels.empty(); }

    /** The peaks and loudness of file samples [fromSample, toSample) for one channel, or for
        all channels together with channel = -1. Fractional ends are fine. */
    Column get (int channel, double fromSample, double toSample) const;

    /** Which level get() reads for a column this many samples wide (for tests). */
    static int levelFor (double samplesPerColumn) noexcept;

    /** Fed blocks of audio in order, then finish() gives the peaks. */
    class Builder
    {
    public:
        explicit Builder (int numChannels);
        void add (const float* const* data, int numSamples);
        Peaks finish (double sampleRate);

    private:
        struct Acc { float lo = 0, hi = 0; double sq = 0; };
        std::vector<Acc> acc;
        int filled = 0;
        juce::int64 total = 0;
        std::vector<std::vector<std::array<std::int16_t, 3>>> base;
        void flush();
    };

private:
    // channels[ch][level][bin] = { lo, hi, rms } scaled to +-32767
    using Bin = std::array<std::int16_t, 3>;
    std::vector<std::array<std::vector<Bin>, numLevels>> channels;
    struct Acc { float lo = 0, hi = 0; double sq = 0, weight = 0; };
    void gather (int channel, int level, juce::int64 from, juce::int64 to, Acc&) const;
};
} // namespace campus::wave
