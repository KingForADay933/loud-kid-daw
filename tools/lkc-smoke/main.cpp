// lkc-smoke: runs a few LoudKidCore pieces on test signals and checks the results.
// Exit code 0 and "LKC SMOKE PASSED" when everything is in range.

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

#include <LoudKidCore/dsp/Biquad.h>
#include <LoudKidCore/dsp/LookaheadLimiter.h>
#include <LoudKidCore/dsp/LoudnessMeter.h>
#include <LoudKidCore/dsp/TruePeak.h>
#include <LoudKidCore/ui/LkaLook.h>

// LoudKidCore asks each product to name its settings file once (LkaLook.h).
// Campus's own name, so its theme settings never mix with a plug-in's.
const char* lkc::productSettingsName() { return "Campus"; }

#include <cmath>
#include <cstdio>

namespace
{
constexpr double sampleRate = 48000.0;
int failures = 0;

void check (bool ok, const char* what, double value)
{
    std::printf ("%s  %-46s %.3f\n", ok ? "ok  " : "FAIL", what, value);
    if (! ok)
        ++failures;
}

juce::AudioBuffer<float> sine (double hz, float gain, double seconds)
{
    const int n = (int) (sampleRate * seconds);
    juce::AudioBuffer<float> b (2, n);
    for (int i = 0; i < n; ++i)
    {
        const auto v = gain * (float) std::sin (juce::MathConstants<double>::twoPi * hz * i / sampleRate);
        b.setSample (0, i, v);
        b.setSample (1, i, v);
    }
    return b;
}

float peakDb (const juce::AudioBuffer<float>& b, int from)
{
    float p = 0.0f;
    for (int ch = 0; ch < b.getNumChannels(); ++ch)
        for (int i = from; i < b.getNumSamples(); ++i)
            p = juce::jmax (p, std::abs (b.getSample (ch, i)));
    return juce::Decibels::gainToDecibels (p, -200.0f);
}
} // namespace

int main()
{
    std::printf ("LoudKidCore smoke test\n");

    // 1. Biquad: a +6 dB bell at 1 kHz is +6 dB at 1 kHz and flat far away.
    {
        const auto c = lkc::BiquadCoeffs::peak (sampleRate, 1000.0, 1.0, 6.0);
        const double atCentre = juce::Decibels::gainToDecibels (std::abs (c.response (sampleRate, 1000.0)));
        const double atLow = juce::Decibels::gainToDecibels (std::abs (c.response (sampleRate, 20.0)));
        check (std::abs (atCentre - 6.0) < 0.05, "Biquad bell gain at 1 kHz (dB)", atCentre);
        check (std::abs (atLow) < 0.1, "Biquad bell gain at 20 Hz (dB)", atLow);
    }

    // 2. LoudnessMeter: a stereo 997 Hz sine at -20 dBFS reads -20 LUFS (BS.1770).
    {
        auto b = sine (997.0, juce::Decibels::decibelsToGain (-20.0f), 5.0);
        lkc::LoudnessMeter meter;
        meter.prepare (sampleRate, 2);
        juce::dsp::AudioBlock<const float> block (b);
        for (size_t start = 0; start < block.getNumSamples(); start += 512)
            meter.process (block.getSubBlock (start, juce::jmin<size_t> (512, block.getNumSamples() - start)));
        check (std::abs (meter.getIntegrated() + 20.0f) < 0.2f, "LoudnessMeter integrated (LUFS)", meter.getIntegrated());
        check (std::abs (meter.getTruePeak() + 20.0f) < 0.2f, "LoudnessMeter true peak (dBTP)", meter.getTruePeak());
    }

    // 3. TruePeakDetector on its own: a full-scale sine near fs/4 at 45 degrees has
    //    sample peaks of -3 dB but a true peak near 0 dB.
    {
        lkc::TruePeakDetector tp;
        tp.reset();
        float maxTp = 0.0f;
        for (int i = 0; i < 4800; ++i)
        {
            const auto x = (float) std::sin (juce::MathConstants<double>::halfPi * i + juce::MathConstants<double>::pi / 4.0);
            maxTp = juce::jmax (maxTp, tp.push (0, x));
        }
        const auto db = juce::Decibels::gainToDecibels (maxTp);
        check (db > -0.6f && db < 0.3f, "TruePeakDetector fs/4 sine (dBTP)", db);
    }

    // 4. LookaheadLimiter: a +6 dBFS sine comes out at or under a -1 dBFS ceiling.
    {
        auto b = sine (220.0, juce::Decibels::decibelsToGain (6.0f), 2.0);
        lkc::LookaheadLimiter lim;
        lim.prepare (sampleRate, {});
        const float ceiling = juce::Decibels::decibelsToGain (-1.0f);
        lim.reset (1.0f, ceiling);
        for (int start = 0; start < b.getNumSamples(); start += 512)
        {
            const int n = juce::jmin (512, b.getNumSamples() - start);
            float* chans[2] = { b.getWritePointer (0, start), b.getWritePointer (1, start) };
            lim.process (chans, 2, n, 1.0f, ceiling, 100.0f, false);
        }
        const auto out = peakDb (b, (int) sampleRate / 2); // after the gain has settled
        check (out <= -0.99f, "LookaheadLimiter peak, ceiling -1 dBFS (dBFS)", out);
        check (lim.getLatencySamples() > 0, "LookaheadLimiter latency (samples)", lim.getLatencySamples());
    }

    std::printf (failures == 0 ? "LKC SMOKE PASSED\n" : "LKC SMOKE FAILED (%d)\n", failures);
    return failures == 0 ? 0 : 1;
}
