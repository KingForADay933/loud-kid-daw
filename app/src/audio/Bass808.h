// LKA Campus: 808, the built-in gliding sub-bass generator (stock effects plan, generator 2). AGPLv3.
//
// A mono sine voice with a pitch drop at the start of every note ("punch"), a long exponential
// decay, drive and a tone filter. It plays one note at a time:
//   - a note that starts while another key is still held GLIDES to the new pitch over the Glide
//     time without restarting the envelope. That is how Spec 6's "slide to next note" flag
//     sounds, because the engine holds a slide note until just after the next one starts;
//   - a note that starts after the last one was released restarts the voice (a new hit) but
//     keeps the oscillator's phase, so the restart never clicks;
//   - releasing a key while an older one is still held glides back to the older one.
// By default a note rings out through its whole Length whatever the note's length (how 808 one
// shots behave in the step grid); "Cut at note end" fades it 30 ms after the last key goes up.
//
// Clean-room LKA DSP. It needs nothing from LoudKidCore or JUCE's DSP module, so the timeline
// tests can check it headless, like Duck.
#pragma once
#include "Processor.h"
#include <array>

namespace campus
{
class Bass808 final : public engine::Processor
{
public:
    struct Param { const char* id; const char* name; double min, max, def; const char* unit; };
    enum Index { level, length, glide, punch, punchTime, drive, tone, velocity, cut, numParams };
    static const std::array<Param, numParams>& params();

    explicit Bass808 (const juce::var& savedParams = {});

    void prepare (double sampleRate, int maxBlock) override;
    void process (float* const* channels, int numChannels, int numSamples, const engine::ProcessContext&) noexcept override;
    void setParameter (const juce::String& paramId, double value) override;
    void allNotesOff() noexcept override { silenceNext = true; }
    double getParameter (const juce::String& paramId) const;

    // Automation (Spec 18): every parameter, updated every 32 samples like the other built-ins.
    std::vector<AutoParam> automatableParameters() const override;
    int automationIndex (const juce::String& paramId) const override;
    autom::Range automationRange (int index) const override;
    void setAutomatedValue (int index, double value) noexcept override;
    bool automatesInSubBlocks() const noexcept override { return true; }

    /** For the editor and tests: the voice's current pitch in MIDI notes (glide and punch
        included), or -1 when silent. */
    double currentPitch() const noexcept { return shownPitch.load(); }

private:
    void noteOn (int note, int velocity) noexcept;
    void noteOff (int note) noexcept;
    void render (float* left, float* right, int numSamples) noexcept;
    void startGlide (double toNote) noexcept;

    std::array<std::atomic<float>, numParams> values;
    std::atomic<bool> silenceNext { false };
    std::atomic<double> shownPitch { -1.0 };

    double rate = 48000.0;
    // Held keys, oldest first (mono, last-note priority).
    std::array<int, 16> held {};
    int numHeld = 0;

    bool active = false, releasing = false;
    double phase = 0.0;               // 0..1
    double pitch = 36.0, target = 36.0, glideStep = 0.0;   // MIDI notes; per-sample glide step
    int glideLeft = 0;
    double punchAmount = 0.0;         // semitones above the pitch, decaying to 0
    float amp = 0.0f, peak = 1.0f;    // envelope and this hit's velocity gain
    int attackLeft = 0;
    float attackStep = 0.0f;
    float tone1 = 0.0f, tone2 = 0.0f; // filter state (2-pole, 12 dB/oct)
    float smoothedCutoff = 4000.0f, smoothedLevel = 1.0f;
};
} // namespace campus
