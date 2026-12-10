// LKA Campus engine spike. AGPLv3. See LICENSE.md at the repo root.
#include "Processors.h"
#include <cmath>

namespace campus
{
void Biquad::design (Type type, double sampleRate, double freq, double q, double gainDb) noexcept
{
    const double A = std::pow (10.0, gainDb / 40.0);
    const double w0 = juce::MathConstants<double>::twoPi * freq / sampleRate;
    const double cw = std::cos (w0), sw = std::sin (w0);
    const double alpha = sw / (2.0 * q);
    double B0, B1, B2, A0, A1, A2;

    switch (type)
    {
        case Type::peak:
            B0 = 1 + alpha * A;  B1 = -2 * cw;  B2 = 1 - alpha * A;
            A0 = 1 + alpha / A;  A1 = -2 * cw;  A2 = 1 - alpha / A;
            break;
        case Type::lowShelf:
        {
            const double sq = 2 * std::sqrt (A) * alpha;
            B0 = A * ((A + 1) - (A - 1) * cw + sq);
            B1 = 2 * A * ((A - 1) - (A + 1) * cw);
            B2 = A * ((A + 1) - (A - 1) * cw - sq);
            A0 = (A + 1) + (A - 1) * cw + sq;
            A1 = -2 * ((A - 1) + (A + 1) * cw);
            A2 = (A + 1) + (A - 1) * cw - sq;
            break;
        }
        case Type::highShelf:
        default:
        {
            const double sq = 2 * std::sqrt (A) * alpha;
            B0 = A * ((A + 1) + (A - 1) * cw + sq);
            B1 = -2 * A * ((A - 1) + (A + 1) * cw);
            B2 = A * ((A + 1) + (A - 1) * cw - sq);
            A0 = (A + 1) - (A - 1) * cw + sq;
            A1 = 2 * ((A - 1) - (A + 1) * cw);
            A2 = (A + 1) - (A - 1) * cw - sq;
            break;
        }
    }

    b0 = (float) (B0 / A0); b1 = (float) (B1 / A0); b2 = (float) (B2 / A0);
    a1 = (float) (A1 / A0); a2 = (float) (A2 / A0);
    reset();
}

static float coefFor (double sampleRate, double ms)
{
    return (float) std::exp (-1.0 / (sampleRate * ms * 0.001));
}

//==============================================================================
void EqCompStandIn::prepare (double sr, int, int)
{
    bands[0].design (Biquad::Type::lowShelf, sr, 120.0, 0.7, 2.0);
    bands[1].design (Biquad::Type::peak, sr, 400.0, 1.0, -2.5);
    bands[2].design (Biquad::Type::peak, sr, 3000.0, 1.2, 1.5);
    bands[3].design (Biquad::Type::highShelf, sr, 10000.0, 0.7, 2.0);
    attackCoef = coefFor (sr, 10.0);
    releaseCoef = coefFor (sr, 120.0);
    envelope = 0.0f;
}

void EqCompStandIn::process (float* const* ch, int numChannels, int n) noexcept
{
    const int numCh = juce::jmin (numChannels, 2);
    for (int i = 0; i < n; ++i)
    {
        float peakSq = 0.0f;
        for (int c = 0; c < numCh; ++c)
        {
            float x = ch[c][i];
            for (auto& b : bands)
                x = b.tick (x, c);
            ch[c][i] = x;
            peakSq = juce::jmax (peakSq, x * x);
        }

        const float coef = peakSq > envelope ? attackCoef : releaseCoef;
        envelope = coef * envelope + (1.0f - coef) * peakSq;
        const float levelDb = 10.0f * std::log10 (envelope + 1.0e-12f);
        const float over = levelDb - threshDb;
        const float grDb = over > 0.0f ? over * (1.0f / ratio - 1.0f) : 0.0f;
        const float g = std::pow (10.0f, (grDb + makeupDb) * 0.05f);

        for (int c = 0; c < numCh; ++c)
            ch[c][i] *= g;
    }
}

//==============================================================================
void BusGlueStandIn::prepare (double sr, int maxBlock, int numChannels)
{
    delay.allocate (numChannels, lookahead);
    gainBuf.assign ((size_t) maxBlock, 1.0f);
    attackCoef = coefFor (sr, 3.0);
    releaseCoef = coefFor (sr, 200.0);
    envelope = 0.0f;
    gain = 1.0f;
}

void BusGlueStandIn::process (float* const* ch, int numChannels, int n) noexcept
{
    const int numCh = juce::jmin (numChannels, 2);
    n = juce::jmin (n, (int) gainBuf.size());

    // Detect on the undelayed signal; apply to the delayed signal.
    for (int i = 0; i < n; ++i)
    {
        float peakSq = 0.0f;
        for (int c = 0; c < numCh; ++c)
            peakSq = juce::jmax (peakSq, ch[c][i] * ch[c][i]);

        const float coef = peakSq > envelope ? attackCoef : releaseCoef;
        envelope = coef * envelope + (1.0f - coef) * peakSq;
        const float levelDb = 10.0f * std::log10 (envelope + 1.0e-12f);
        const float over = levelDb + 12.0f;
        const float grDb = over > 0.0f ? over * (1.0f / 2.0f - 1.0f) : 0.0f;
        gainBuf[(size_t) i] = std::pow (10.0f, grDb * 0.05f);
    }

    delay.process (ch, numChannels, n, lookahead);

    for (int c = 0; c < numCh; ++c)
        juce::FloatVectorOperations::multiply (ch[c], gainBuf.data(), n);
}

//==============================================================================
void MasterStandIn::prepare (double sr, int maxBlock, int numChannels)
{
    eq[0].design (Biquad::Type::lowShelf, sr, 80.0, 0.7, 1.0);
    eq[1].design (Biquad::Type::peak, sr, 2500.0, 0.8, 0.5);
    eq[2].design (Biquad::Type::highShelf, sr, 12000.0, 0.7, 1.0);
    delay.allocate (numChannels, lookahead);
    dqCap = lookahead + 3;
    dqValue.assign ((size_t) dqCap, 0.0f);
    dqIndex.assign ((size_t) dqCap, 0);
    dqHead = dqSize = 0;
    sampleIndex = 0;
    gainBuf.assign ((size_t) maxBlock, 1.0f);
    gain = 1.0f;
    attackStep = 1.0f / (float) lookahead;
    releaseCoef = coefFor (sr, 150.0);
}

void MasterStandIn::process (float* const* ch, int numChannels, int n) noexcept
{
    const int numCh = juce::jmin (numChannels, 2);
    n = juce::jmin (n, (int) gainBuf.size());

    for (int i = 0; i < n; ++i)
    {
        float peak = 0.0f;
        for (int c = 0; c < numCh; ++c)
        {
            float x = ch[c][i];
            for (auto& b : eq)
                x = b.tick (x, c);
            ch[c][i] = x;
            peak = juce::jmax (peak, std::abs (x));
        }

        // Push into the sliding-max deque, dropping smaller values from the back.
        while (dqSize > 0 && dqValue[(size_t) ((dqHead + dqSize - 1) % dqCap)] <= peak)
            --dqSize;
        const int slot = (dqHead + dqSize) % dqCap;
        dqValue[(size_t) slot] = peak;
        dqIndex[(size_t) slot] = sampleIndex;
        ++dqSize;
        // Drop the front once it has left the window.
        while (dqIndex[(size_t) dqHead] <= sampleIndex - (lookahead + 1))
        {
            dqHead = (dqHead + 1) % dqCap;
            --dqSize;
        }
        ++sampleIndex;

        const float windowPeak = dqValue[(size_t) dqHead];
        const float target = windowPeak > ceiling ? ceiling / windowPeak : 1.0f;
        if (target < gain)
            gain = juce::jmax (target, gain - attackStep);
        else
            gain = target + releaseCoef * (gain - target);
        gainBuf[(size_t) i] = gain;
    }

    delay.process (ch, numChannels, n, lookahead);

    for (int c = 0; c < numCh; ++c)
        juce::FloatVectorOperations::multiply (ch[c], gainBuf.data(), n);
}
}
