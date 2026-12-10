// LKA Campus engine spike. AGPLv3. See LICENSE.md at the repo root.
#pragma once
#include "Lockfree.h"
#include <juce_audio_basics/juce_audio_basics.h>

namespace campus
{
/** A processor that lives outside any one playback graph (Spec 3, "No clicks on swap").
    Old and new graphs share it, so its state carries on across a swap.
    prepare() runs on the message thread before the processor joins a graph. */
class SharedProcessor
{
public:
    virtual ~SharedProcessor() = default;
    virtual juce::String name() const = 0;
    virtual void prepare (double sampleRate, int maxBlock, int numChannels) = 0;
    virtual void process (float* const* ch, int numChannels, int n) noexcept = 0;
    virtual int latencySamples() const noexcept { return 0; }
};

/** Second-order filter, transposed direct form II, coefficients from the
    public-domain RBJ audio EQ cookbook formulas. */
struct Biquad
{
    enum class Type { lowShelf, peak, highShelf };
    void design (Type type, double sampleRate, double freq, double q, double gainDb) noexcept;
    void reset() noexcept { for (auto& s : z) s[0] = s[1] = 0.0f; }

    inline float tick (float x, int c) noexcept
    {
        auto& s = z[(size_t) c];
        const float y = b0 * x + s[0];
        s[0] = b1 * x - a1 * y + s[1];
        s[1] = b2 * x - a2 * y;
        return y;
    }

    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    std::array<std::array<float, 2>, 2> z {};
};

/** Stand-in for a LoudKidCore EQ + compressor channel module, used until the
    LoudKidCore split lands. Four EQ bands then a feed-forward RMS compressor. */
class EqCompStandIn : public SharedProcessor
{
public:
    juce::String name() const override { return "EQ+Comp stand-in"; }
    void prepare (double sampleRate, int maxBlock, int numChannels) override;
    void process (float* const* ch, int numChannels, int n) noexcept override;

private:
    std::array<Biquad, 4> bands;
    float envelope = 0.0f, attackCoef = 0.0f, releaseCoef = 0.0f;
    float threshDb = -18.0f, ratio = 3.0f, makeupDb = 4.0f;
};

/** Stand-in for Assembly (bus glue): 77-sample lookahead compressor. */
class BusGlueStandIn : public SharedProcessor
{
public:
    static constexpr int lookahead = 77;
    juce::String name() const override { return "Assembly stand-in (77 smp)"; }
    void prepare (double sampleRate, int maxBlock, int numChannels) override;
    void process (float* const* ch, int numChannels, int n) noexcept override;
    int latencySamples() const noexcept override { return lookahead; }

private:
    DelayLine delay;
    std::vector<float> gainBuf;
    float envelope = 0.0f, attackCoef = 0.0f, releaseCoef = 0.0f, gain = 1.0f;
};

/** Stand-in for Honor Roll (mastering): EQ then an 857-sample lookahead peak limiter.
    The latency matches Honor Roll's reported 857 samples at 48 kHz. */
class MasterStandIn : public SharedProcessor
{
public:
    static constexpr int lookahead = 857;
    juce::String name() const override { return "Honor Roll stand-in (857 smp)"; }
    void prepare (double sampleRate, int maxBlock, int numChannels) override;
    void process (float* const* ch, int numChannels, int n) noexcept override;
    int latencySamples() const noexcept override { return lookahead; }

private:
    std::array<Biquad, 3> eq;
    DelayLine delay;
    // Sliding-window maximum of the detector over the lookahead window (monotonic deque).
    std::vector<float> dqValue;
    std::vector<int64_t> dqIndex;
    int dqHead = 0, dqSize = 0, dqCap = 0;
    int64_t sampleIndex = 0;
    std::vector<float> gainBuf;
    float gain = 1.0f, attackStep = 0.0f, releaseCoef = 0.0f;
    float ceiling = 0.89f; // about -1 dBFS
};

/** Test node for the delay-compensation check: delays only, and reports that delay. */
class PureDelay : public SharedProcessor
{
public:
    explicit PureDelay (int samples) : amount (samples) {}
    juce::String name() const override { return "Pure delay " + juce::String (amount); }
    void prepare (double, int, int numChannels) override { line.allocate (numChannels, amount); }
    void process (float* const* ch, int numChannels, int n) noexcept override { line.process (ch, numChannels, n, amount); }
    int latencySamples() const noexcept override { return amount; }

private:
    int amount;
    DelayLine line;
};

/** Multiplies by a fixed gain (-1 inverts polarity). */
class FixedGain : public SharedProcessor
{
public:
    explicit FixedGain (float g) : gain (g) {}
    juce::String name() const override { return "Gain " + juce::String (gain); }
    void prepare (double, int, int) override {}
    void process (float* const* ch, int numChannels, int n) noexcept override
    {
        for (int c = 0; c < numChannels; ++c)
            juce::FloatVectorOperations::multiply (ch[c], gain, n);
    }

private:
    float gain;
};
}
