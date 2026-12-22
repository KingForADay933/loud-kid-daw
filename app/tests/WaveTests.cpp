// LKA Campus waveform overview tests (detailed waveforms): the peak pyramid WaveformCache
// builds and the timeline draws from. Headless. AGPLv3.
#include "WavePeaks.h"
#include "WaveZoom.h"
#include <cmath>
#include <cstdio>

using namespace campus::wave;

namespace
{
int* gChecks = nullptr;
int* gFailures = nullptr;

void expect (bool ok, const juce::String& what)
{
    ++*gChecks;
    if (! ok)
    {
        ++*gFailures;
        std::printf ("  [FAIL] %s\n", what.toRawUTF8());
    }
}

bool near (double a, double b, double tol = 0.002) { return std::abs (a - b) <= tol; }

/** Builds peaks from two channels, fed in uneven blocks like a file reader would. */
Peaks build (const std::vector<float>& l, const std::vector<float>& r, double rate = 48000.0)
{
    Peaks::Builder b (2);
    size_t pos = 0;
    const int blocks[] { 1000, 7, 4096, 333 };
    int k = 0;
    while (pos < l.size())
    {
        const int n = (int) juce::jmin<size_t> ((size_t) blocks[k++ % 4], l.size() - pos);
        const float* data[] { l.data() + pos, r.data() + pos };
        b.add (data, n);
        pos += (size_t) n;
    }
    return b.finish (rate);
}
} // namespace

void runWaveTests (int& checks, int& failures)
{
    gChecks = &checks;
    gFailures = &failures;
    std::printf ("Waveform peaks\n");

    // Levels: 16, 128, 1024, 8192, 65536 samples per value.
    expect (Peaks::binSize (0) == 16 && Peaks::binSize (4) == 65536, "bin sizes");
    expect (Peaks::levelFor (5.0) == 0 && Peaks::levelFor (40.0) == 0, "deep zoom reads the finest level");
    expect (Peaks::levelFor (128.0) == 1 && Peaks::levelFor (1500.0) == 2, "wider columns read coarser levels");
    expect (Peaks::levelFor (1.0e9) == 4, "the coarsest level is the limit");

    // A 0.8 sine on the left, silence on the right, with one click on the right.
    const int n = 200003; // not a multiple of any bin size
    std::vector<float> left ((size_t) n), right ((size_t) n, 0.0f);
    for (int i = 0; i < n; ++i) left[(size_t) i] = 0.8f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 440.0 * i / 48000.0);
    right[123457] = -0.9f;
    const auto p = build (left, right, 44100.0);

    expect (p.numChannels() == 2 && p.lengthInSamples == n && p.sampleRate == 44100.0, "length, channels and rate are kept");

    const auto whole = p.get (0, 0, n);
    expect (whole.valid && near (whole.hi, 0.8) && near (whole.lo, -0.8), "whole file: left peaks");
    expect (near (whole.rms, 0.8 / std::sqrt (2.0), 0.01), "whole file: left loudness is a sine's RMS");

    const auto silent = p.get (1, 0, 100000);
    expect (silent.valid && near (silent.hi, 0) && near (silent.lo, 0) && near (silent.rms, 0), "silent right channel");

    // The click survives every zoom: one fine column, a medium column and the whole file.
    expect (near (p.get (1, 123450, 123470).lo, -0.9), "a one-sample click shows when zoomed in");
    expect (near (p.get (1, 120000, 125000).lo, -0.9), "a click shows at medium zoom");
    expect (near (p.get (1, 0, n).lo, -0.9), "a click shows when zoomed all the way out");
    expect (near (p.get (1, 123480, 123600).lo, 0), "the columns beside the click stay quiet");
    expect (near (p.get (1, 0, 123440).lo, 0) && near (p.get (1, 123480, n).lo, 0),
            "wide columns beside the click stay quiet (the coarse values are not smeared)");

    // Both channels together: widest peaks, loudness averaged by power.
    const auto both = p.get (-1, 0, 100000);
    expect (near (both.hi, 0.8) && near (both.lo, -0.8), "both channels: the widest peaks");
    expect (near (both.rms, 0.8 / 2.0, 0.01), "both channels: loudness is the power average");

    // Fine detail: a 16-sample column follows the sine instead of showing the whole swing.
    const int quarter = 48000 / 440 / 4; // about where the sine peaks
    const auto rising = p.get (0, 0, 8);
    expect (rising.valid && rising.hi < 0.7f, "a column at the start of a sine is not full height");
    const auto top = p.get (0, quarter - 4, quarter + 4);
    expect (top.hi > 0.75f && top.lo > 0.5f, "a column at the sine's top sits high");

    // Edges.
    expect (! p.get (0, -500, -1).valid, "before the file: nothing");
    expect (! p.get (0, n, n + 100).valid, "after the file: nothing");
    expect (p.get (0, -10, 10).valid, "a column over the file's start is drawn");
    expect (p.get (0, n - 2, n + 30).valid, "the last, partial value is drawn");
    expect (p.get (0, 500, 400).valid, "reversed ends are fine");

    // A channel number past a mono file reads its only channel.
    Peaks::Builder mono (1);
    const float* data[] { left.data() };
    mono.add (data, 1000);
    const auto m = mono.finish (48000.0);
    expect (m.numChannels() == 1 && m.get (1, 0, 1000).valid, "mono file: any channel reads the one channel");

    Peaks::Builder empty (2);
    const auto e = empty.finish (48000.0);
    expect (e.isEmpty() && ! e.get (-1, 0, 100).valid, "an empty file draws nothing");

    // Waveform height per track (WaveZoom.h).
    using namespace campus::wavezoom;
    expect (near (scaleFor (0), 1.0), "normal height is 1x");
    expect (near (scaleFor (stepsPerDouble), 2.0) && near (scaleFor (-stepsPerDouble), 0.5), "two steps double or halve it");
    expect (near (scaleFor (maxSteps + 9), 32.0) && near (scaleFor (minSteps - 9), 0.25), "it stops at 32x and 0.25x");
    expect (label (0) == "1x" && label (1) == "1.4x" && label (2) == "2x" && label (-2) == "0.5x" && label (minSteps) == "0.25x",
            "the heights read as 1x, 1.4x, 2x, 0.5x, 0.25x");
}
