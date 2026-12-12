// A tiny VST3 for Campus's plug-in tests (Spec 11): built as an effect (CampusTestFx) and as an
// instrument (CampusTestSynth, CAMPUS_TEST_SYNTH=1). Never shipped. AGPLv3.
//
// Effect: gain (dB), a reported latency with a matching delay, a "nan" switch that outputs NaN
// (the bad-output test), and a side-chain input that "listen" sends to the output.
// Instrument: a sine for each held note.
#include <juce_audio_processors/juce_audio_processors.h>

namespace
{
class TestPlugin final : public juce::AudioProcessor
{
public:
    TestPlugin()
       #if CAMPUS_TEST_SYNTH
        : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
       #else
        : AudioProcessor (BusesProperties()
                              .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                              .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                              .withInput ("Sidechain", juce::AudioChannelSet::stereo(), false)),
       #endif
          state (*this, nullptr, "STATE", {
              std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "gain", 1 }, "Gain", -24.0f, 24.0f, 0.0f),
              std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "nan", 1 }, "NaN", false),
              std::make_unique<juce::AudioParameterInt> (juce::ParameterID { "latency", 1 }, "Latency", 0, 2048, 0),
              std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "listen", 1 }, "Listen to sidechain", false) })
    {
    }

    const juce::String getName() const override
    {
       #if CAMPUS_TEST_SYNTH
        return "Campus Test Synth";
       #else
        return "Campus Test Fx";
       #endif
    }

    bool isBusesLayoutSupported (const BusesLayout& l) const override
    {
        const auto out = l.getMainOutputChannelSet();
        if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono()) return false;
       #if ! CAMPUS_TEST_SYNTH
        if (l.getMainInputChannelSet() != out) return false;
        const auto sc = l.getChannelSet (true, 1);
        if (! sc.isDisabled() && sc != out) return false;
       #endif
        return true;
    }

    void prepareToPlay (double sampleRate, int) override
    {
        rate = sampleRate;
        delay.setSize (2, 4096);
        delay.clear();
        writePos = 0;
        latency = (int) *state.getRawParameterValue ("latency");
        setLatencySamples (latency);
        phases.fill (0.0);
        held.fill (false);
    }
    void releaseResources() override {}

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override
    {
        juce::ScopedNoDenormals nd;
        const int n = buffer.getNumSamples();
        const int outCh = getMainBusNumOutputChannels();
       #if CAMPUS_TEST_SYNTH
        for (const auto m : midi)
        {
            const auto msg = m.getMessage();
            if (msg.isNoteOn()) held[(size_t) msg.getNoteNumber()] = true;
            else if (msg.isNoteOff() || msg.isAllNotesOff()) { if (msg.isAllNotesOff()) held.fill (false); else held[(size_t) msg.getNoteNumber()] = false; }
        }
        buffer.clear();
        for (int note = 0; note < 128; ++note)
        {
            if (! held[(size_t) note]) continue;
            const double inc = juce::MathConstants<double>::twoPi * juce::MidiMessage::getMidiNoteInHertz (note) / rate;
            for (int i = 0; i < n; ++i)
            {
                const float v = 0.25f * (float) std::sin (phases[(size_t) note]);
                phases[(size_t) note] += inc;
                for (int c = 0; c < outCh; ++c) buffer.addSample (c, i, v);
            }
        }
       #else
        juce::ignoreUnused (midi);
        if (*state.getRawParameterValue ("listen") > 0.5f && getBusCount (true) > 1 && getBus (true, 1)->isEnabled())
        {
            auto sc = getBusBuffer (buffer, true, 1);
            for (int c = 0; c < outCh; ++c) buffer.copyFrom (c, 0, sc, juce::jmin (c, sc.getNumChannels() - 1), 0, n);
        }
       #endif
        buffer.applyGain (0, n, juce::Decibels::decibelsToGain (state.getRawParameterValue ("gain")->load()));
        if (latency > 0)
        {
            for (int i = 0; i < n; ++i)
            {
                for (int c = 0; c < juce::jmin (2, outCh); ++c)
                {
                    const float in = buffer.getSample (c, i);
                    const int readPos = (writePos - latency + 4096) % 4096;
                    buffer.setSample (c, i, delay.getSample (c, readPos));
                    delay.setSample (c, writePos, in);
                }
                writePos = (writePos + 1) % 4096;
            }
        }
        if (*state.getRawParameterValue ("nan") > 0.5f)
            buffer.setSample (0, 0, std::numeric_limits<float>::quiet_NaN());
    }

    double getTailLengthSeconds() const override { return 0.0; }
    bool acceptsMidi() const override { return CAMPUS_TEST_SYNTH != 0; }
    bool producesMidi() const override { return false; }
    bool hasEditor() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override { return new juce::GenericAudioProcessorEditor (*this); }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& mb) override
    {
        if (auto xml = state.copyState().createXml()) copyXmlToBinary (*xml, mb);
    }
    void setStateInformation (const void* data, int size) override
    {
        if (auto xml = getXmlFromBinary (data, size)) state.replaceState (juce::ValueTree::fromXml (*xml));
    }

private:
    juce::AudioProcessorValueTreeState state;
    double rate = 48000.0;
    juce::AudioBuffer<float> delay;
    int writePos = 0, latency = 0;
    std::array<double, 128> phases {};
    std::array<bool, 128> held {};
};
} // namespace

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new TestPlugin(); }
