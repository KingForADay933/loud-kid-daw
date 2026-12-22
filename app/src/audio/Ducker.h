// LKA Campus: Duck, the built-in sidechain compressor (Spec 10, "Sidechain"). AGPLv3.
//
// None of the LKA plug-ins has a sidechain input, and VST3 hosting (Spec 11) comes later, so
// Campus ships one small processor that does: put Duck on a strip, sidechain another strip to
// it ("Sidechain to this" in the routing view), and the strip ducks under the source (the
// classic 808-under-the-kick move). It needs nothing from LoudKidCore, so the timeline tests
// can check it headless.
#pragma once
#include "DuckParams.h"
#include "Processor.h"

namespace campus
{
class Ducker final : public engine::Processor
{
public:
    static const std::array<DuckParam, 5>& params() { return duckParams; }

    explicit Ducker (const juce::var& savedParams = {});

    void prepare (double sampleRate, int maxBlock) override;
    void process (float* const* channels, int numChannels, int numSamples, const engine::ProcessContext&) noexcept override;
    void setParameter (const juce::String& paramId, double value) override;
    std::optional<double> defaultValue (const juce::String& paramId) const override
    {
        for (auto& p : params()) if (paramId == p.id) return p.def;
        return std::nullopt;
    }
    bool hasSidechainInput() const noexcept override { return true; }
    void allNotesOff() noexcept override { env = 0.0f; gain = 1.0f; }

    double getParameter (const juce::String& paramId) const;
    /** Deepest gain reduction since the last call, dB (0 or negative), for the editor's meter. */
    float takeReductionDb() noexcept { return reductionDb.exchange (0.0f); }

private:
    void updateCoefficients() noexcept;

    std::atomic<float> threshold { -24.0f }, ratio { 4.0f }, attackMs { 2.0f }, releaseMs { 120.0f }, depth { -24.0f };
    std::atomic<bool> coefficientsDirty { true };
    std::atomic<float> reductionDb { 0.0f };
    double rate = 48000.0;
    float attackCoef = 0.0f, releaseCoef = 0.0f;
    float env = 0.0f, gain = 1.0f;
};
} // namespace campus
