// LKA Campus: Duck, the built-in sidechain compressor. AGPLv3.
#include "Ducker.h"
#include <cmath>

namespace campus
{
const std::array<Ducker::Param, 5>& Ducker::params()
{
    static const std::array<Param, 5> p { {
        { "threshold", "Threshold", -60.0, 0.0, -24.0, "dB" },
        { "ratio",     "Ratio",       1.0, 20.0,  4.0, ":1" },
        { "attack",    "Attack",      0.1, 50.0,  2.0, "ms" },
        { "release",   "Release",    10.0, 1000.0, 120.0, "ms" },
        { "depth",     "Depth",     -48.0, 0.0, -24.0, "dB" },
    } };
    return p;
}

Ducker::Ducker (const juce::var& savedParams)
{
    if (auto* obj = savedParams.getDynamicObject())
        for (auto& prop : obj->getProperties())
            setParameter (prop.name.toString(), (double) prop.value);
}

void Ducker::prepare (double sampleRate, int)
{
    rate = sampleRate > 0 ? sampleRate : 48000.0;
    updateCoefficients();
    env = 0.0f;
    gain = 1.0f;
}

void Ducker::setParameter (const juce::String& id, double value)
{
    for (auto& p : params())
    {
        if (id != p.id) continue;
        const float v = (float) juce::jlimit (p.min, p.max, value);
        if (id == "threshold") threshold = v;
        else if (id == "ratio") ratio = v;
        else if (id == "attack") attackMs = v;
        else if (id == "release") releaseMs = v;
        else if (id == "depth") depth = v;
        coefficientsDirty = true;
        return;
    }
}

double Ducker::getParameter (const juce::String& id) const
{
    if (id == "threshold") return threshold.load();
    if (id == "ratio") return ratio.load();
    if (id == "attack") return attackMs.load();
    if (id == "release") return releaseMs.load();
    if (id == "depth") return depth.load();
    return 0.0;
}

void Ducker::updateCoefficients() noexcept
{
    auto coef = [this] (float ms) { return (float) std::exp (-1.0 / (juce::jmax (0.01, (double) ms) * 0.001 * rate)); };
    attackCoef = coef (attackMs.load());
    releaseCoef = coef (releaseMs.load());
}

void Ducker::process (float* const* ch, int numChannels, int n, const engine::ProcessContext& ctx) noexcept
{
    if (coefficientsDirty.exchange (false))
        updateCoefficients();

    const float thr = threshold.load (std::memory_order_relaxed);
    const float slope = 1.0f - 1.0f / juce::jmax (1.0f, ratio.load (std::memory_order_relaxed));
    const float floorDb = depth.load (std::memory_order_relaxed);
    const float* sl = ctx.sidechain != nullptr ? ctx.sidechain[0] : nullptr;
    const float* sr = ctx.sidechain != nullptr ? ctx.sidechain[1] : nullptr;
    float deepest = 0.0f;

    for (int i = 0; i < n; ++i)
    {
        // Peak envelope of the sidechain (silence when nothing feeds it).
        const float x = sl != nullptr ? juce::jmax (std::abs (sl[i]), std::abs (sr[i])) : 0.0f;
        env = x > env ? attackCoef * env + (1.0f - attackCoef) * x
                      : releaseCoef * env + (1.0f - releaseCoef) * x;
        float targetDb = 0.0f;
        if (env > 1.0e-6f)
        {
            const float over = juce::Decibels::gainToDecibels (env, -120.0f) - thr;
            if (over > 0.0f)
                targetDb = juce::jmax (floorDb, -over * slope);
        }
        // The envelope already carries attack and release; a short smoother stops zipper noise.
        const float target = juce::Decibels::decibelsToGain (targetDb);
        gain += (target - gain) * 0.02f;
        for (int c = 0; c < juce::jmin (2, numChannels); ++c)
            ch[c][i] *= gain;
        deepest = juce::jmin (deepest, targetDb);
    }
    if (deepest < reductionDb.load (std::memory_order_relaxed))
        reductionDb.store (deepest, std::memory_order_relaxed);
}
} // namespace campus
